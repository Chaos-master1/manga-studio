#!/usr/bin/env python3
"""Crow Studio pose sidecar bridge.

Output contract (parsed by src/ai/PoseSidecar.cpp):
  {"body": [[x,y,s] x17],
   "left_hand": [[x,y,s] x21], "right_hand": [[x,y,s] x21],   # both or neither
   "face": [[x,y,s] x68]}                                      # optional, dlib-68

All coordinates are IMAGE-NORMALIZED 2D (0..1 relative to the input image).
Body order is COCO-17; hands are MediaPipe 21-point (0=wrist, 1..4 thumb,
5..8 index, 9..12 middle, 13..16 ring, 17..20 little).

Upstream research backends (GVHMR, kimodo, WiLoR) have unstable Python APIs
and registration-gated weights, so this bridge does NOT bundle them or guess
their import paths. Instead it accepts either:

  1. --backend-cmd "<command>" (or env CROW_POSE_BACKEND_CMD):
     a command that receives {image} and {out} placeholders, e.g.
       --backend-cmd "python my_wrapper.py --image {image} --out {out}"
     and writes the contract JSON above.

  2. Adapter modules on PYTHONPATH named crow_gvhmr_adapter.py,
     crow_kimodo_adapter.py or crow_wilor_adapter.py, each exposing
     estimate(image_path, text="") -> dict in the contract format.
     Example adapter for GVHMR: run the upstream demo, read its SMPL joints
     and predicted camera, project them to image-normalized 2D (weak
     perspective: x = 0.5 + s*X + tx, y = 0.5 + s*Y + ty in HMR camera
     convention), and map SMPL-24 -> COCO-17:
       left_shoulder=16, right_shoulder=17, left_elbow=18, right_elbow=19,
       left_wrist=20, right_wrist=21, left_hip=1, right_hip=2,
       left_knee=4, right_knee=5, left_ankle=7, right_ankle=8
     (SMPL has no nose/eyes/ears; synthesize them around joint 15 with low
     confidence, or leave them at the image center with score 0.0).
     Adapter API is responsible for real projection; this bridge never
     min-max stretches a skeleton to fill the frame.

If no backend succeeds, writes {"error": "..."} and exits 2 so the C++
caller falls back to DWPose/MoveNet with a clear message.

Usage: python pose_sidecar.py --image photo.jpg --out result.json
"""

import argparse
import importlib
import json
import os
import shlex
import subprocess
import sys


def write_out(path, obj):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f)


def clamp01(v):
    try:
        v = float(v)
    except Exception:
        return 0.5
    if v != v or v in (float("inf"), float("-inf")):
        return 0.5
    return min(1.0, max(0.0, v))


def pts(seq, n):
    """Normalize an iterable of points to [[x,y,s], ...] with clamp guards."""
    out = []
    for p in list(seq)[:n]:
        try:
            if isinstance(p, dict):
                x, y = p.get("x", 0.5), p.get("y", 0.5)
                s = p.get("score", p.get("confidence", 1.0))
            else:
                vals = list(p)
                x = vals[0] if len(vals) > 0 else 0.5
                y = vals[1] if len(vals) > 1 else 0.5
                s = vals[2] if len(vals) > 2 else 1.0
        except Exception:
            x, y, s = 0.5, 0.5, 0.0
        out.append([clamp01(x), clamp01(y), clamp01(s)])
    return out


def validate_result(raw):
    """Return a sanitized contract dict or raise ValueError."""
    if not isinstance(raw, dict):
        raise ValueError("backend returned %s, expected dict" % type(raw).__name__)
    if raw.get("error"):
        raise ValueError(str(raw["error"]))
    body = pts(raw.get("body") or [], 17)
    if len(body) < 17:
        raise ValueError("backend returned %d body joints (need 17)" % len(body))
    out = {"body": body}
    left = raw.get("left_hand") or []
    right = raw.get("right_hand") or []
    if left or right:
        left = pts(left, 21)
        right = pts(right, 21)
        if len(left) < 21 or len(right) < 21:
            raise ValueError("backend returned incomplete hands (need 21+21 points)")
        out["left_hand"] = left
        out["right_hand"] = right
    face = pts(raw.get("face") or [], 68)
    if len(face) >= 68:
        out["face"] = face
    return out


def _quote_arg(path):
    if os.name == "nt":
        escaped = str(path).replace('"', '\\"')
        return '"' + escaped + '"'
    return shlex.quote(str(path))


def _substitute_placeholder(cmd, token, value):
    quoted_token = '"' + token + '"'
    if quoted_token in cmd:
        return cmd.replace(quoted_token, _quote_arg(value))
    single_token = "'" + token + "'"
    if single_token in cmd:
        return cmd.replace(single_token, _quote_arg(value))
    return cmd.replace(token, _quote_arg(value))


def run_backend_cmd(cmd, image_path, out_path):
    if "{image}" not in cmd or "{out}" not in cmd:
        return None, "--backend-cmd must contain {image} and {out} placeholders"
    rendered = _substitute_placeholder(cmd, "{image}", image_path)
    rendered = _substitute_placeholder(rendered, "{out}", out_path)
    try:
        proc = subprocess.run(rendered, shell=True, timeout=240)
    except Exception as e:
        return None, "backend command failed to start (%s)" % e
    if proc.returncode != 0:
        return None, "backend command exited with code %d" % proc.returncode
    try:
        with open(out_path, "r", encoding="utf-8") as f:
            raw = json.load(f)
    except Exception as e:
        return None, "backend command did not write valid JSON (%s)" % e
    try:
        return validate_result(raw), None
    except ValueError as e:
        return None, str(e)


def try_adapter(module_name, image_path, text):
    try:
        spec = importlib.util.find_spec(module_name)
    except Exception as e:
        return None, "%s lookup failed (%s)" % (module_name, e)
    if spec is None:
        return None, (
            "%s not found on PYTHONPATH; install the backend and provide a "
            "thin adapter module (see scripts/pose_sidecar.py docstring) or "
            "use --backend-cmd" % module_name
        )
    try:
        mod = importlib.import_module(module_name)
        estimate = getattr(mod, "estimate", None)
        if estimate is None:
            return (
                None,
                "%s exposes no estimate(image_path, text='') function" % module_name,
            )
        raw = estimate(image_path, text=text)
        return validate_result(raw), None
    except ValueError as e:
        return None, str(e)
    except Exception as e:
        return None, "%s inference failed (%s)" % (module_name, e)


def main():
    ap = argparse.ArgumentParser(description="Crow Studio pose sidecar bridge")
    ap.add_argument("--image", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument(
        "--text", default="", help="optional prompt for text/keyframe backends (kimodo)"
    )
    ap.add_argument(
        "--backend-cmd", default=os.environ.get("CROW_POSE_BACKEND_CMD", "")
    )
    args = ap.parse_args()

    if not os.path.isfile(args.image):
        write_out(args.out, {"error": "input image not found: %s" % args.image})
        return 2

    if args.backend_cmd:
        result, err = run_backend_cmd(args.backend_cmd, args.image, args.out)
        if result is not None:
            write_out(args.out, result)
            return 0
        write_out(args.out, {"error": "backend command: " + (err or "unknown error")})
        return 2

    errors = []
    for module_name, needs_text in (
        ("crow_gvhmr_adapter", False),
        ("crow_kimodo_adapter", True),
        ("crow_wilor_adapter", True),
    ):
        if needs_text and not args.text:
            # WiLoR/kimodo adapters still run for hand-only or keyframe output;
            # only skip kimodo when it explicitly needs a prompt.
            if module_name == "crow_kimodo_adapter":
                errors.append(
                    "crow_kimodo_adapter: pass --text (kimodo is text/keyframe -> motion)"
                )
                continue
        result, err = try_adapter(module_name, args.image, args.text)
        if result is not None:
            write_out(args.out, result)
            return 0
        errors.append("%s: %s" % (module_name, err))

    write_out(
        args.out,
        {"error": "No pose sidecar backend available. " + "; ".join(errors)},
    )
    return 2


if __name__ == "__main__":
    sys.exit(main())
