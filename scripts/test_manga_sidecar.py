#!/usr/bin/env python3
"""Unit tests for scripts/manga_render_sidecar.py (runs in mock mode, zero GPU weights needed)."""

import base64
import io
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

os.environ["CROW_MANGA_SIDECAR_MOCK"] = "1"
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from fastapi.testclient import TestClient
import manga_render_sidecar as sidecar


def _pil_to_b64(img: Image.Image) -> str:
    buf = io.BytesIO()
    img.save(buf, format="PNG")
    return base64.b64encode(buf.getvalue()).decode("ascii")


def _b64_to_pil(b64_s: str) -> Image.Image:
    return Image.open(io.BytesIO(base64.b64decode(b64_s))).convert("RGB")


def main() -> None:
    # 1. Bucket snapping
    assert sidecar.snap_sdxl_bucket(1024, 1024) == (1024, 1024)
    assert sidecar.snap_sdxl_bucket(1600, 900) == (1344, 768)
    assert sidecar.snap_sdxl_bucket(600, 1100) == (768, 1344)
    assert sidecar.snap_sdxl_bucket(1200, 920) == (1152, 896)
    print("CHECK 1 PASS: snap_sdxl_bucket")

    # 2. Conditioning preprocessors
    syn_depth = Image.new("RGB", (320, 240), (240, 240, 240))
    ImageDraw.Draw(syn_depth).ellipse([100, 60, 220, 200], fill=(30, 30, 30))
    d_out = sidecar.prepare_depth_condition(syn_depth, (512, 384))
    assert d_out.size == (512, 384) and d_out.mode == "RGB"
    d_arr = np.array(d_out)[:, :, 0]
    # Foreground ellipse should be brighter than dark background after auto-inversion.
    assert d_arr[192, 256] > d_arr[8, 8], "Expected FG brighter than BG"

    syn_ink = Image.new("RGB", (320, 240), (255, 255, 255))
    ImageDraw.Draw(syn_ink).rectangle([90, 50, 230, 190], outline=(0, 0, 0), width=4)
    c_out = sidecar.prepare_canny_condition(syn_ink, (512, 384))
    assert c_out.size == (512, 384) and c_out.mode == "RGB"
    assert int(np.array(c_out).max()) == 255
    print("CHECK 2 PASS: prepare_depth_condition & prepare_canny_condition")

    # 3. API endpoints
    client = TestClient(sidecar.create_app(sidecar.MangaPipelineEngine()))
    h = client.get("/health")
    assert h.status_code == 200 and h.json()["status"] == "ok" and h.json()["mock"] is True
    p = client.get("/presets")
    assert p.status_code == 200 and len(p.json()["presets"]) == 4
    print("CHECK 3 PASS: /health & /presets (4 presets)")

    # 4. Render B&W Shonen Jump preset
    depth_b64 = _pil_to_b64(syn_depth)
    ink_b64 = _pil_to_b64(syn_ink)
    r_bw = client.post(
        "/render-panel",
        json={
            "prompt": "1boy, katana, rooftop sunset, determined",
            "style_preset": "Shonen Jump B&W",
            "depth_b64": depth_b64,
            "ink_b64": ink_b64,
            "output_width": 640,
            "output_height": 480,
            "seed": 42,
        },
    )
    assert r_bw.status_code == 200, r_bw.text
    jbw = r_bw.json()
    img_bw = _b64_to_pil(jbw["image_b64"])
    assert img_bw.size == (640, 480)
    bw_arr = np.array(img_bw, dtype=np.int16)
    max_chroma = int(np.max(np.abs(bw_arr[:, :, 0] - bw_arr[:, :, 1])) + np.max(np.abs(bw_arr[:, :, 1] - bw_arr[:, :, 2])))
    assert max_chroma == 0, f"Expected pure monochrome output, got chroma diff {max_chroma}"
    print("CHECK 4 PASS: /render-panel Shonen Jump B&W monochrome")

    # 5. Render Webtoon Full Color preset
    r_col = client.post(
        "/render-panel",
        json={
            "prompt": "1boy, katana, neon city, dramatic lighting",
            "style_preset": "Webtoon Full Color",
            "composite_b64": ink_b64,
            "depth_b64": depth_b64,
            "ink_b64": ink_b64,
            "output_width": 480,
            "output_height": 640,
            "seed": 77,
        },
    )
    assert r_col.status_code == 200, r_col.text
    jcol = r_col.json()
    assert jcol["bucket"] == [768, 1344] or jcol["bucket"] == [896, 1152]
    img_col = _b64_to_pil(jcol["image_b64"])
    assert img_col.size == (480, 640)
    col_arr = np.array(img_col, dtype=np.int16)
    chroma_col = int(np.max(np.abs(col_arr[:, :, 0] - col_arr[:, :, 2])))
    assert chroma_col > 10, f"Expected colored webtoon output, got chroma {chroma_col}"
    print("CHECK 5 PASS: /render-panel Webtoon Full Color")

    # 6. Error handling (missing all images -> 400)
    r_err = client.post("/render-panel", json={"prompt": "empty"})
    assert r_err.status_code == 400
    print("CHECK 6 PASS: /render-panel invalid payload -> 400")

    # 7. Batch prompt pre-encoding (/prepare-prompts)
    r_prep = client.post(
        "/prepare-prompts",
        json={
            "items": [
                {"prompt": "1boy, rooftop sunset", "style_preset": "Shonen Jump B&W"},
                {"prompt": "1girl, torii gate", "style_preset": "Webtoon Full Color"},
            ]
        },
    )
    assert r_prep.status_code == 200, r_prep.text
    jp = r_prep.json()
    assert jp["status"] == "ok" and jp["encoded"] == 2
    print("CHECK 7 PASS: /prepare-prompts batch encode")

    print("test_manga_sidecar.py: ALL CHECKS PASSED")


if __name__ == "__main__":
    main()
