"""Build and sign Crow Studio `.crowpack` bundles compatible byte-for-byte with
C++ `CrowPackManager::computeManifestDigest()` / `verifyAndInspectPack()`.
"""

from __future__ import annotations

import hashlib
import io
import json
import re
import zipfile
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from PIL import Image, ImageDraw

SAFE_PACK_ID_RE = re.compile(r"^[a-z0-9][a-z0-9_-]{1,63}$")


def is_safe_relative_asset_path(rel_path: str) -> bool:
    if not rel_path or rel_path.startswith("/") or rel_path.startswith("\\"):
        return False
    if ".." in rel_path or ":" in rel_path:
        return False
    norm = rel_path.replace("\\", "/")
    if norm in (".", "") or norm.startswith("../") or norm.startswith("/"):
        return False
    return True


def infer_asset_category(rel_path: str) -> str:
    low = rel_path.lower()
    if low.endswith(".crowchar") or low.endswith(".vrm"):
        return "character"
    if low.endswith(".vrma"):
        return "pose"
    if low.endswith(".glb"):
        return "prop"
    if "style" in low:
        return "stylepack"
    if "tone" in low:
        return "tone"
    if "stage" in low or "set" in low:
        return "stageset"
    return "asset"


def compute_manifest_digest(manifest: dict) -> str:
    """Byte-for-byte match with C++ CrowPackManager::computeManifestDigest()."""
    h = hashlib.sha256()

    def feed(s: str) -> None:
        h.update(str(s).encode("utf-8"))
        h.update(b"\n")

    feed("crowpack/1")
    feed(manifest.get("packId", ""))
    feed(manifest.get("name", ""))
    feed(manifest.get("author", ""))
    feed(manifest.get("version", "1.0.0"))
    feed(manifest.get("description", ""))
    feed(str(int(manifest.get("minSchemaVersion", 1))))
    feed(str(int(manifest.get("maxSchemaVersion", 2))))
    feed(manifest.get("aiProvenanceTag", "clean-room"))
    feed(manifest.get("createdUtc", ""))

    assets = sorted(manifest.get("assets", []), key=lambda e: e.get("relativePath", ""))
    for e in assets:
        line = f"{e['relativePath']}|{e['category']}|{e['sha256']}|{int(e['byteSize'])}"
        feed(line)

    return h.hexdigest()


def verify_crowpack_bytes(data: bytes) -> Tuple[bool, Optional[dict], Optional[bytes], str]:
    """Validate a `.crowpack` ZIP archive strictly matching C++ CrowPackManager rules."""
    if not data:
        return False, None, None, "Empty archive."
    try:
        zf = zipfile.ZipFile(io.BytesIO(data), mode="r")
    except Exception as exc:
        return False, None, None, f"Invalid ZIP archive: {exc}"

    with zf:
        names = zf.namelist()
        if "manifest.json" not in names:
            return False, None, None, "CrowPack archive missing manifest.json."
        for n in names:
            if not is_safe_relative_asset_path(n):
                return False, None, None, f"Unsafe entry path in CrowPack: {n}"
        try:
            raw_manifest = zf.read("manifest.json")
            root = json.loads(raw_manifest.decode("utf-8"))
        except Exception as exc:
            return False, None, None, f"Malformed manifest.json: {exc}"

        if root.get("schema") != "crowpack/1":
            return False, None, None, "Unsupported CrowPack schema version."

        pack_id = str(root.get("packId", ""))
        if not SAFE_PACK_ID_RE.match(pack_id):
            return False, None, None, f"Invalid packId '{pack_id}' (use lowercase a-z, 0-9, -, _)."

        min_sv = int(root.get("minSchemaVersion", 1))
        max_sv = int(root.get("maxSchemaVersion", 2))
        if min_sv > 2 or max_sv < 1:
            return False, None, None, f"Schema range [{min_sv}..{max_sv}] incompatible with Studio schema v2."

        assets = root.get("assets")
        if not isinstance(assets, list) or not assets:
            return False, None, None, "CrowPack manifest contains no assets."

        name_set = set(names)
        for ent in assets:
            rel = str(ent.get("relativePath", ""))
            if not is_safe_relative_asset_path(rel):
                return False, None, None, f"Unsafe path in manifest: {rel}"
            if rel not in name_set:
                return False, None, None, f"Missing listed asset: {rel}"
            payload = zf.read(rel)
            expected_size = int(ent.get("byteSize", -1))
            expected_sha = str(ent.get("sha256", ""))
            actual_sha = hashlib.sha256(payload).hexdigest()
            if len(payload) != expected_size or actual_sha != expected_sha:
                return False, None, None, f"SHA-256 mismatch (tampered or corrupted asset): {rel}"

        expected_digest = compute_manifest_digest(root)
        if expected_digest != str(root.get("manifestDigestSha256", "")):
            return False, None, None, "CrowPack manifest digest verification failed."

        preview_bytes = zf.read("preview.png") if "preview.png" in name_set else None
        return True, root, preview_bytes, ""


def build_signed_crowpack_bytes(
    manifest_in: dict,
    asset_payloads: Dict[str, bytes],
    preview_png_bytes: Optional[bytes] = None,
) -> Tuple[bytes, dict]:
    created = manifest_in.get("createdUtc") or datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    assets_list: List[dict] = []

    buf = io.BytesIO()
    with zipfile.ZipFile(buf, mode="w", compression=zipfile.ZIP_DEFLATED) as zf:
        for rel_raw, payload in asset_payloads.items():
            rel = rel_raw.replace("\\", "/")
            if not is_safe_relative_asset_path(rel) or rel == "manifest.json":
                raise ValueError(f"Invalid CrowPack asset path: {rel}")
            assets_list.append(
                {
                    "relativePath": rel,
                    "category": infer_asset_category(rel),
                    "sha256": hashlib.sha256(payload).hexdigest(),
                    "byteSize": len(payload),
                }
            )
            zf.writestr(rel, payload)

        if preview_png_bytes:
            assets_list.append(
                {
                    "relativePath": "preview.png",
                    "category": "preview",
                    "sha256": hashlib.sha256(preview_png_bytes).hexdigest(),
                    "byteSize": len(preview_png_bytes),
                }
            )
            info = zipfile.ZipInfo("preview.png")
            info.compress_type = zipfile.ZIP_STORED
            zf.writestr(info, preview_png_bytes)

        manifest = {
            "schema": "crowpack/1",
            "packId": manifest_in["packId"],
            "name": manifest_in["name"],
            "author": manifest_in.get("author", "Crow Studio"),
            "version": manifest_in.get("version", "1.0.0"),
            "description": manifest_in.get("description", ""),
            "minSchemaVersion": int(manifest_in.get("minSchemaVersion", 1)),
            "maxSchemaVersion": int(manifest_in.get("maxSchemaVersion", 2)),
            "aiProvenanceTag": manifest_in.get("aiProvenanceTag", "clean-room"),
            "createdUtc": created,
            "assets": assets_list,
        }
        manifest["manifestDigestSha256"] = compute_manifest_digest(manifest)
        zf.writestr("manifest.json", json.dumps(manifest, indent=2).encode("utf-8"))

    return buf.getvalue(), manifest


def render_thumbnail_png(title: str, subtitle: str, badge: str, accent_rgb: Tuple[int, int, int]) -> bytes:
    w, h = 480, 300
    img = Image.new("RGB", (w, h), (17, 21, 30))
    draw = ImageDraw.Draw(img)

    # Subtle diagonal manga speedline/grid backdrop
    for i in range(-h, w + h, 26):
        draw.line([(i, 0), (i + 90, h)], fill=(26, 32, 46), width=1)

    # Accent header bar + framed preview card
    ar, ag, ab = accent_rgb
    draw.rectangle([0, 0, w, 6], fill=accent_rgb)
    draw.rounded_rectangle([22, 26, w - 22, h - 26], radius=12, fill=(24, 29, 41), outline=(56, 66, 88), width=2)

    # Stylized manga panel graphic
    draw.rectangle([42, 48, 220, 185], fill=(248, 248, 244), outline=(14, 16, 22), width=3)
    draw.polygon([(234, 48), (w - 42, 48), (w - 42, 130), (222, 130)], fill=(240, 240, 235), outline=(14, 16, 22), width=3)
    draw.polygon([(222, 142), (w - 42, 142), (w - 42, 185), (210, 185)], fill=(ar // 2 + 24, ag // 2 + 24, ab // 2 + 24), outline=(14, 16, 22), width=3)

    # Halftone dot accents inside left panel
    for yy in range(62, 174, 14):
        for xx in range(56, 206, 14):
            rad = 2 if (xx + yy) < 250 else 1
            draw.ellipse([xx - rad, yy - rad, xx + rad, yy + rad], fill=(32, 36, 48))

    # Badge pill
    draw.rounded_rectangle([42, 204, 162, 230], radius=6, fill=accent_rgb)
    draw.text((54, 211), badge.upper(), fill=(255, 255, 255))

    # Title & subtitle
    draw.text((42, 238), title[:38], fill=(242, 245, 250))
    draw.text((42, 256), subtitle[:52], fill=(158, 170, 192))

    out = io.BytesIO()
    img.save(out, format="PNG")
    return out.getvalue()


STARTER_PACK_SPECS = [
    {
        "packId": "crow-shonen-action-templates",
        "name": "Shonen Action Page Layouts",
        "author": "Crow First-Party",
        "version": "1.2.0",
        "category": "template",
        "license": "CC0",
        "tags": "action,shonen,layouts,slant,b5",
        "description": "Six dynamic diagonal and full-bleed action page templates tuned for B5 tankobon and Shonen Jump+ pacing.",
        "accent": (220, 61, 52),
        "payloads": {
            "templates/action_clash.json": json.dumps({
                "id": "tpl-action-clash",
                "name": "Action Clash Diagonal",
                "gutter": 0.016,
                "panels": [
                    {"x": 0.06, "y": 0.05, "w": 0.88, "h": 0.24},
                    {"x": 0.06, "y": 0.31, "w": 0.44, "h": 0.31},
                    {"x": 0.50, "y": 0.31, "w": 0.44, "h": 0.31},
                    {"x": 0.06, "y": 0.64, "w": 0.88, "h": 0.30},
                ],
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-seinen-screentones",
        "name": "Seinen Fine Screentone Suite",
        "author": "Crow First-Party",
        "version": "1.0.0",
        "category": "tone",
        "license": "CC0",
        "tags": "screentone,halftone,60lpi,seinen,print",
        "description": "High-resolution 60-LPI / 85-LPI halftone dot, rain-hatch, and moody gradient screentone definitions for crisp 600 DPI print.",
        "accent": (72, 118, 224),
        "payloads": {
            "tones/seinen_60lpi.json": json.dumps({
                "presets": [
                    {"id": "tone-60lpi-10", "name": "60 LPI 10%", "density": 0.10, "angle": 45.0, "scale": 0.65},
                    {"id": "tone-60lpi-25", "name": "60 LPI 25%", "density": 0.25, "angle": 45.0, "scale": 0.65},
                    {"id": "tone-60lpi-45", "name": "60 LPI 45%", "density": 0.45, "angle": 45.0, "scale": 0.65},
                    {"id": "tone-kakeami-night", "name": "Kake-ami Shadow", "density": 0.62, "angle": 30.0, "scale": 0.55},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-expressive-balloons",
        "name": "Expressive Dialogue Balloons",
        "author": "KuroLettering",
        "version": "1.1.0",
        "category": "balloon",
        "license": "CC-BY-4.0",
        "tags": "balloon,lettering,shout,whisper,narration",
        "description": "Clean ink-weight speech ovals, jagged shout bursts, double-hairline narration boxes, and cloud thought bubbles.",
        "accent": (156, 86, 224),
        "payloads": {
            "balloons/expressive_set.json": json.dumps({
                "styles": [
                    {"id": "bal-sharp-shout", "name": "Razor Shout", "borderWidth": 0.0055, "shape": "burst"},
                    {"id": "bal-noir-caption", "name": "Noir Caption", "borderWidth": 0.0032, "shape": "double_rect"},
                    {"id": "bal-quiet-whisper", "name": "Quiet Whisper", "borderWidth": 0.0024, "dashed": True},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-kinetic-sfx-pack",
        "name": "Kinetic Manga SFX Vault",
        "author": "InkStorm Studio",
        "version": "1.0.0",
        "category": "sfx",
        "license": "CC0",
        "tags": "sfx,onomatopoeia,slash,impact,b&w",
        "description": "High-contrast black-and-white Japanese and English kinetic sound effect presets built for published print manga.",
        "accent": (232, 140, 56),
        "payloads": {
            "sfx/kinetic_bw.json": json.dumps({
                "items": [
                    {"id": "sfx-shing-bw", "label": "SHING!!", "primaryColor": "#111318", "accentColor": "#ffffff"},
                    {"id": "sfx-gooo-bw", "label": "ゴゴゴゴ", "primaryColor": "#000000", "accentColor": "#f4f4f0"},
                    {"id": "sfx-don-bw", "label": "DON!!", "primaryColor": "#111318", "accentColor": "#ffffff"},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-sumie-ink-brushes",
        "name": "Sumi-e & G-Pen Brush Pack",
        "author": "SumiWorks",
        "version": "2.0.0",
        "category": "brush",
        "license": "Crow-Free",
        "tags": "brush,gpen,sumie,drybrush,mypaint",
        "description": "Analog nib G-Pen, dry Sumi-e brush, and tapered hair-line presets calibrated for Clip-grade pressure curves.",
        "accent": (36, 176, 152),
        "payloads": {
            "brushes/sumie_gpen.json": json.dumps({
                "brushes": [
                    {"id": "br-gpen-crisp", "name": "G-Pen Crisp", "baseWidth": 2.4, "pressureCurve": 1.65, "analogGrain": 0.06},
                    {"id": "br-sumie-dry", "name": "Sumi-e Dry", "baseWidth": 6.5, "pressureCurve": 1.25, "analogGrain": 0.48},
                    {"id": "br-hair-taper", "name": "Hair Taper", "baseWidth": 1.1, "pressureCurve": 2.10, "analogGrain": 0.02},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-noir-look-recipes",
        "name": "Neo-Tokyo Noir Look Recipes",
        "author": "Crow First-Party",
        "version": "1.0.0",
        "category": "stylepack",
        "license": "CC0",
        "tags": "style,noir,lt,lighting,rain,contrast",
        "description": "One-click LT ink threshold, beta-nuri solid black shadow ratio, and rain/blinds atmospheric presets.",
        "accent": (98, 108, 134),
        "payloads": {
            "styles/noir_look.json": json.dumps({
                "recipes": [
                    {"id": "look-noir-rain", "name": "Midnight Rain Ink", "screentonePitchPx": 3.0, "betaNuriThreshold": 0.28, "weatherMode": 1},
                    {"id": "look-seinen-office", "name": "Office Blinds Noir", "screentonePitchPx": 3.2, "betaNuriThreshold": 0.26, "weatherMode": 4},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-action-pose-bank",
        "name": "Hero Action Pose Bank",
        "author": "PoseLab",
        "version": "1.3.0",
        "category": "pose",
        "license": "CC-BY-4.0",
        "tags": "pose,3d,action,katana,landing,combat",
        "description": "Balanced combat stances, rooftop landings, and expressive hand-grip presets ready for VRM 0.0 / 1.0 avatars.",
        "accent": (214, 72, 128),
        "payloads": {
            "poses/action_stances.json": json.dumps({
                "poses": [
                    {"id": "pose-low-draw", "name": "Low Iai Draw", "handRight": "Sword Grip", "handLeft": "Closed Fist"},
                    {"id": "pose-rooftop-crouch", "name": "Rooftop Crouch", "handRight": "Open Palm", "handLeft": "Closed Fist"},
                    {"id": "pose-point-accuse", "name": "Dramatic Accuse", "handRight": "Pointing", "handLeft": "Relaxed"},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
    {
        "packId": "crow-cinematic-props-starter",
        "name": "Cinematic Stage Props Spec",
        "author": "StageCraft3D",
        "version": "1.0.0",
        "category": "prop",
        "license": "CC0",
        "tags": "props,stage,rooftop,katana,lantern,lighting",
        "description": "Socket placement presets and staging blueprints for katana grips, alley lanterns, and rooftop camera framing.",
        "accent": (56, 152, 214),
        "payloads": {
            "props/socket_presets.json": json.dumps({
                "sockets": [
                    {"propKey": "katana", "socketBone": "rightHand", "gripOffset": [0.0, 0.02, 0.0]},
                    {"propKey": "torii_gate", "socketBone": "floor", "scale": 1.0},
                    {"propKey": "street_lamp", "socketBone": "floor", "scale": 1.15},
                ]
            }, indent=2).encode("utf-8"),
        },
    },
]


def generate_seed_packs(out_dir: Path) -> List[Tuple[dict, bytes, bytes]]:
    out_dir.mkdir(parents=True, exist_ok=True)
    generated: List[Tuple[dict, bytes, bytes]] = []
    for spec in STARTER_PACK_SPECS:
        thumb = render_thumbnail_png(spec["name"], spec["description"], spec["category"], spec["accent"])
        pack_bytes, manifest = build_signed_crowpack_bytes(
            {
                "packId": spec["packId"],
                "name": spec["name"],
                "author": spec["author"],
                "version": spec["version"],
                "description": spec["description"],
                "minSchemaVersion": 1,
                "maxSchemaVersion": 2,
                "aiProvenanceTag": "clean-room",
            },
            spec["payloads"],
            thumb,
        )
        manifest["category"] = spec["category"]
        manifest["license"] = spec["license"]
        manifest["tags"] = spec["tags"]
        (out_dir / f"{spec['packId']}.crowpack").write_bytes(pack_bytes)
        (out_dir / f"{spec['packId']}.png").write_bytes(thumb)
        generated.append((manifest, pack_bytes, thumb))
    return generated


if __name__ == "__main__":
    target = Path(__file__).parent / "data" / "seed_preview"
    packs = generate_seed_packs(target)
    print(f"Generated {len(packs)} signed .crowpack seed bundles in {target}")
