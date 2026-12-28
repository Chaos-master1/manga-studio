#!/usr/bin/env python3
"""Crow Studio v11.0 — Local RTX Neural Manga Renderer Sidecar.

Turns Crow Studio's 3D structural conditioning passes (Depth + Ink/Lineart + Composite)
into publication-grade manga / webtoon panels using Animagine XL 4.0 + Dual ControlNet
(Depth + Canny, `-small` fp16) + fp16-safe SDXL VAE, tuned automatically for available VRAM.

Endpoints:
  GET  /health         — service status, device, VRAM, loaded state, mock mode
  GET  /presets        — available elite manga/webtoon style presets
  POST /render-panel   — renders one panel from base64 PNG conditioning maps

Environment variables:
  CROW_MANGA_HOST          (default: 127.0.0.1)
  CROW_MANGA_PORT          (default: 8788)
  CROW_MANGA_MODEL         (default: cagliostrolab/animagine-xl-4.0)
  CROW_MANGA_SIDECAR_MOCK  (set to 1 for deterministic unit tests without GPU weights)
"""

from __future__ import annotations

import argparse
import base64
import io
import json
import math
import os
import struct
import threading
import time
import traceback
from typing import Dict, List, Optional, Tuple

os.environ.setdefault("PYTORCH_CUDA_ALLOC_CONF", "garbage_collection_threshold:0.6,max_split_size_mb:128")

import cv2
import numpy as np
from fastapi import FastAPI, HTTPException
from PIL import Image, ImageDraw, ImageFilter, ImageOps
from pydantic import BaseModel, Field

DEFAULT_HOST = os.environ.get("CROW_MANGA_HOST", "127.0.0.1")
DEFAULT_PORT = int(os.environ.get("CROW_MANGA_PORT", "8788"))
DEFAULT_MODEL_ID = os.environ.get("CROW_MANGA_MODEL", "cagliostrolab/animagine-xl-4.0")
DEFAULT_VAE_ID = "madebyollin/sdxl-vae-fp16-fix"
DEFAULT_DEPTH_CN_ID = "diffusers/controlnet-depth-sdxl-1.0-small"
DEFAULT_CANNY_CN_ID = "diffusers/controlnet-canny-sdxl-1.0-small"

SDXL_BUCKETS: List[Tuple[int, int]] = [
    (1024, 1024),
    (1152, 896),
    (1216, 832),
    (1344, 768),
    (896, 1152),
    (832, 1216),
    (768, 1344),
]

STYLE_PRESETS: Dict[str, Dict[str, object]] = {
    "Shonen Jump B&W": {
        "positive_suffix": (
            "monochrome, greyscale, manga, clean g-pen ink lineart, detailed anime face, "
            "expressive eyes, screentone shading, balanced contrast, masterpiece, high score, absurdres"
        ),
        "negative_prompt": (
            "color, colorful, silhouette, faceless, dark face, obscured face, 3d, cgi, lowres, "
            "bad anatomy, bad hands, extra digits, missing fingers, text, speech bubble, watermark, blurry, "
            "comic border, panel frame, split screen, multiple views, signature"
        ),
        "monochrome": True,
        "default_steps": 24,
        "default_cfg": 6.0,
        "default_depth_scale": 0.48,
        "default_canny_scale": 0.36,
        "depth_end": 0.76,
        "canny_end": 0.62,
    },
    "Seinen Gritty Ink": {
        "positive_suffix": (
            "monochrome, greyscale, seinen manga, heavy crosshatching, "
            "gritty ink wash, chiaroscuro, masterpiece, high score, absurdres"
        ),
        "negative_prompt": (
            "color, colorful, 3d, cgi, flat shading, chibi, lowres, bad anatomy, bad hands, "
            "extra digits, missing fingers, text, speech bubble, watermark, blurry, worst quality, "
            "comic border, panel frame, split screen, multiple views, signature"
        ),
        "monochrome": True,
        "default_steps": 26,
        "default_cfg": 6.0,
        "default_depth_scale": 0.50,
        "default_canny_scale": 0.40,
        "depth_end": 0.78,
        "canny_end": 0.65,
    },
    "Webtoon Full Color": {
        "positive_suffix": (
            "manhwa, webtoon, vibrant anime illustration, cinematic rim lighting, "
            "crisp lineart, detailed background, masterpiece, high score, absurdres"
        ),
        "negative_prompt": (
            "3d, cgi, plastic skin, mannequin, lowres, bad anatomy, bad hands, extra digits, "
            "missing fingers, text, speech bubble, watermark, blurry, worst quality, low quality, "
            "comic border, panel frame, split screen, multiple views, signature"
        ),
        "monochrome": False,
        "default_steps": 24,
        "default_cfg": 6.0,
        "default_depth_scale": 0.48,
        "default_canny_scale": 0.36,
        "depth_end": 0.76,
        "canny_end": 0.62,
    },
    "Cinematic Anime": {
        "positive_suffix": (
            "anime key visual, volumetric lighting, rich color grading, "
            "crisp cel outlines, detailed background, masterpiece, high score, absurdres"
        ),
        "negative_prompt": (
            "3d, cgi, mannequin, lowres, bad anatomy, bad hands, extra digits, "
            "missing fingers, text, speech bubble, watermark, blurry, worst quality, low quality, "
            "comic border, panel frame, split screen, multiple views, signature"
        ),
        "monochrome": False,
        "default_steps": 26,
        "default_cfg": 6.2,
        "default_depth_scale": 0.46,
        "default_canny_scale": 0.34,
        "depth_end": 0.76,
        "canny_end": 0.62,
    },
}


def resolve_preset(name: str) -> Tuple[str, Dict[str, object]]:
    key = (name or "").strip()
    if key in STYLE_PRESETS:
        return key, STYLE_PRESETS[key]
    low = key.lower()
    if "seinen" in low or "gritty" in low:
        return "Seinen Gritty Ink", STYLE_PRESETS["Seinen Gritty Ink"]
    if "webtoon" in low or "manhwa" in low or "color" in low:
        return "Webtoon Full Color", STYLE_PRESETS["Webtoon Full Color"]
    if "cinematic" in low or "anime" in low:
        return "Cinematic Anime", STYLE_PRESETS["Cinematic Anime"]
    return "Shonen Jump B&W", STYLE_PRESETS["Shonen Jump B&W"]


def snap_sdxl_bucket(width: int, height: int) -> Tuple[int, int]:
    w = max(64, int(width or 1024))
    h = max(64, int(height or 1024))
    target_ratio = float(w) / float(h)
    best = SDXL_BUCKETS[0]
    best_diff = float("inf")
    for bw, bh in SDXL_BUCKETS:
        diff = abs((float(bw) / float(bh)) - target_ratio)
        if diff < best_diff:
            best_diff = diff
            best = (bw, bh)
    return best


def decode_b64_image(b64_str: Optional[str]) -> Optional[Image.Image]:
    if not b64_str:
        return None
    raw = b64_str.strip()
    if "," in raw and raw.startswith("data:"):
        raw = raw.split(",", 1)[1]
    try:
        data = base64.b64decode(raw)
        img = Image.open(io.BytesIO(data))
        if img.mode in ("RGBA", "LA") or ("transparency" in img.info):
            rgba = img.convert("RGBA")
            bg = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
            return Image.alpha_composite(bg, rgba).convert("RGB")
        return img.convert("RGB")
    except Exception as exc:
        raise ValueError(f"Invalid base64 image payload: {exc}") from exc


def encode_pil_png_b64(img: Image.Image) -> str:
    buf = io.BytesIO()
    img.save(buf, format="PNG")
    return base64.b64encode(buf.getvalue()).decode("ascii")


def prepare_depth_condition(depth_img: Image.Image, target_size: Tuple[int, int]) -> Image.Image:
    """Normalize depth to [5..250], blur gently to suppress triangle facets, ensure FG=bright."""
    w, h = target_size
    gray = np.array(depth_img.convert("L").resize((w, h), Image.Resampling.BILINEAR), dtype=np.float32)
    mn = float(gray.min())
    mx = float(gray.max())
    if mx - mn > 1.0:
        norm = (gray - mn) / (mx - mn) * 245.0 + 5.0
    else:
        norm = np.full_like(gray, 128.0)

    # Heuristic check: border pixels are usually background; if borders are brighter than center, invert.
    border_vals = np.concatenate([norm[:8, :].ravel(), norm[-8:, :].ravel(), norm[:, :8].ravel(), norm[:, -8:].ravel()])
    ch0, ch1 = h // 4, max(h // 4 + 1, (3 * h) // 4)
    cw0, cw1 = w // 4, max(w // 4 + 1, (3 * w) // 4)
    center_med = float(np.median(norm[ch0:ch1, cw0:cw1]))
    border_med = float(np.median(border_vals))
    if border_med > center_med + 12.0:
        norm = 255.0 - norm

    blurred = cv2.GaussianBlur(norm.astype(np.uint8), (5, 5), 0)
    rgb = np.stack([blurred, blurred, blurred], axis=-1)
    return Image.fromarray(rgb, mode="RGB")


def prepare_canny_condition(src_img: Image.Image, target_size: Tuple[int, int]) -> Image.Image:
    """Blur out halftone dots & jagged 3D seams before extracting crisp Canny structural edges."""
    w, h = target_size
    gray = np.array(src_img.convert("L").resize((w, h), Image.Resampling.BILINEAR), dtype=np.uint8)
    smooth = cv2.GaussianBlur(gray, (7, 7), 0)
    edges = cv2.Canny(smooth, 110, 220)
    rgb = np.stack([edges, edges, edges], axis=-1)
    return Image.fromarray(rgb, mode="RGB")


def build_elliptical_feather_mask(width: int, height: int, inner_ratio: float = 0.68) -> np.ndarray:
    """Return float32 (height, width) mask in [0..1] with smooth cosine falloff to 0 at ellipse edge."""
    w = max(1, int(width))
    h = max(1, int(height))
    ys = (np.arange(h, dtype=np.float32) + 0.5) / float(h) * 2.0 - 1.0
    xs = (np.arange(w, dtype=np.float32) + 0.5) / float(w) * 2.0 - 1.0
    xv, yv = np.meshgrid(xs, ys)
    rad = np.sqrt(xv * xv + yv * yv)
    r_in = float(np.clip(inner_ratio, 0.05, 0.90))
    r_out = 0.98
    t = np.clip((rad - r_in) / max(1e-4, r_out - r_in), 0.0, 1.0)
    mask = 0.5 * (1.0 + np.cos(t * np.pi))
    mask = np.where(rad <= r_in, 1.0, mask)
    mask = np.where(rad >= r_out, 0.0, mask)
    return mask.astype(np.float32)


def build_horizontal_region_mask(
    seq_len: int,
    bucket_w: int,
    bucket_h: int,
    split_x: float = 0.50,
    feather: float = 0.08,
    device=None,
    dtype=None,
):
    """Build a cosine-feathered left-region spatial mask of shape (1, 1, seq_len, 1) for SDXL UNet attn2."""
    import torch

    if seq_len <= 0 or bucket_w <= 0 or bucket_h <= 0:
        return None
    w_lat = int(round(math.sqrt(seq_len * (float(bucket_w) / float(bucket_h)))))
    if w_lat <= 0 or seq_len % w_lat != 0:
        return None
    h_lat = seq_len // w_lat
    if w_lat * h_lat != seq_len:
        return None

    xs = (torch.arange(w_lat, device=device, dtype=torch.float32) + 0.5) / float(w_lat)
    s_lo = float(split_x) - float(feather)
    s_hi = float(split_x) + float(feather)
    if s_hi <= s_lo:
        left_row = (xs <= float(split_x)).to(torch.float32)
    else:
        t = ((xs - s_lo) / (s_hi - s_lo)).clamp(0.0, 1.0)
        left_row = 0.5 * (1.0 + torch.cos(t * math.pi))
        left_row = torch.where(xs <= s_lo, torch.ones_like(left_row), left_row)
        left_row = torch.where(xs >= s_hi, torch.zeros_like(left_row), left_row)

    grid = left_row.unsqueeze(0).expand(h_lat, w_lat).reshape(1, 1, seq_len, 1)
    if dtype is not None:
        grid = grid.to(dtype=dtype)
    return grid


class RegionalSDXLAttnProcessor:
    """Zero-extra-VRAM spatial regional cross-attention processor for SDXL UNet attn2 using PyTorch SDPA."""

    def __init__(self, state: Dict[str, object]) -> None:
        self.state = state

    def __call__(
        self,
        attn,
        hidden_states,
        encoder_hidden_states=None,
        attention_mask=None,
        temb=None,
        *args,
        **kwargs,
    ):
        import torch
        import torch.nn.functional as F

        residual = hidden_states
        if attn.spatial_norm is not None:
            hidden_states = attn.spatial_norm(hidden_states, temb)

        input_ndim = hidden_states.ndim
        if input_ndim == 4:
            batch_size, channel, height, width = hidden_states.shape
            hidden_states = hidden_states.view(batch_size, channel, height * width).transpose(1, 2)

        batch_size, sequence_length, _ = (
            hidden_states.shape if encoder_hidden_states is None else encoder_hidden_states.shape
        )

        if attention_mask is not None:
            attention_mask = attn.prepare_attention_mask(attention_mask, sequence_length, batch_size)
            attention_mask = attention_mask.view(batch_size, attn.heads, -1, attention_mask.shape[-1])

        if attn.group_norm is not None:
            hidden_states = attn.group_norm(hidden_states.transpose(1, 2)).transpose(1, 2)

        query = attn.to_q(hidden_states)
        is_cross = encoder_hidden_states is not None
        if not is_cross:
            encoder_hidden_states = hidden_states
        elif attn.norm_cross:
            encoder_hidden_states = attn.norm_encoder_hidden_states(encoder_hidden_states)

        q_seq = query.shape[1]
        use_regional = (
            is_cross
            and bool(self.state.get("active", False))
            and query.shape[0] == 2
            and self.state.get("left_embeds") is not None
            and self.state.get("right_embeds") is not None
        )

        w_left = None
        if use_regional:
            cache_key = (q_seq, int(self.state["bucket_w"]), int(self.state["bucket_h"]), str(query.device), query.dtype)
            mask_cache: Dict[object, object] = self.state["mask_cache"]  # type: ignore[assignment]
            if cache_key in mask_cache:
                w_left = mask_cache[cache_key]
            else:
                w_left = build_horizontal_region_mask(
                    q_seq,
                    int(self.state["bucket_w"]),
                    int(self.state["bucket_h"]),
                    float(self.state["split_x"]),
                    float(self.state["feather"]),
                    device=query.device,
                    dtype=query.dtype,
                )
                mask_cache[cache_key] = w_left
            if w_left is None:
                use_regional = False

        key = attn.to_k(encoder_hidden_states)
        value = attn.to_v(encoder_hidden_states)
        inner_dim = key.shape[-1]
        head_dim = inner_dim // attn.heads

        query = query.view(query.shape[0], -1, attn.heads, head_dim).transpose(1, 2)
        key = key.view(key.shape[0], -1, attn.heads, head_dim).transpose(1, 2)
        value = value.view(value.shape[0], -1, attn.heads, head_dim).transpose(1, 2)

        if attn.norm_q is not None:
            query = attn.norm_q(query)
        if attn.norm_k is not None:
            key = attn.norm_k(key)

        if use_regional and w_left is not None:
            out_uncond = F.scaled_dot_product_attention(
                query[0:1], key[0:1], value[0:1],
                attn_mask=attention_mask[0:1] if attention_mask is not None else None,
                dropout_p=0.0, is_causal=False,
            )
            l_emb = self.state["left_embeds"]
            r_emb = self.state["right_embeds"]
            if attn.norm_cross:
                l_emb = attn.norm_encoder_hidden_states(l_emb)
                r_emb = attn.norm_encoder_hidden_states(r_emb)
            lk = attn.to_k(l_emb).view(1, -1, attn.heads, head_dim).transpose(1, 2)
            lv = attn.to_v(l_emb).view(1, -1, attn.heads, head_dim).transpose(1, 2)
            rk = attn.to_k(r_emb).view(1, -1, attn.heads, head_dim).transpose(1, 2)
            rv = attn.to_v(r_emb).view(1, -1, attn.heads, head_dim).transpose(1, 2)
            if attn.norm_k is not None:
                lk = attn.norm_k(lk)
                rk = attn.norm_k(rk)
            out_left = F.scaled_dot_product_attention(
                query[1:2], lk, lv, attn_mask=None, dropout_p=0.0, is_causal=False
            )
            out_right = F.scaled_dot_product_attention(
                query[1:2], rk, rv, attn_mask=None, dropout_p=0.0, is_causal=False
            )
            out_cond = w_left * out_left + (1.0 - w_left) * out_right
            hidden_states = torch.cat([out_uncond, out_cond], dim=0)
        else:
            hidden_states = F.scaled_dot_product_attention(
                query, key, value, attn_mask=attention_mask, dropout_p=0.0, is_causal=False
            )

        hidden_states = hidden_states.transpose(1, 2).reshape(query.shape[0], -1, attn.heads * head_dim)
        hidden_states = hidden_states.to(query.dtype)
        hidden_states = attn.to_out[0](hidden_states)
        hidden_states = attn.to_out[1](hidden_states)

        if input_ndim == 4:
            hidden_states = hidden_states.transpose(-1, -2).reshape(batch_size, channel, height, width)
        if attn.residual_connection:
            hidden_states = hidden_states + residual
        hidden_states = hidden_states / attn.rescale_output_factor
        return hidden_states


def apply_monochrome_manga_finish(img: Image.Image) -> Image.Image:
    """Crisp paper-white / pure-black ink finish preserving readable midtones and facial detail."""
    gray = np.array(ImageOps.grayscale(img), dtype=np.float32) / 255.0
    x = np.clip((gray - 0.02) / 0.94, 0.0, 1.0)
    scurve = x * x * (3.0 - 2.0 * x)
    blended = np.clip(0.75 * x + 0.25 * scurve, 0.0, 1.0)
    out_u8 = np.round(blended * 255.0).astype(np.uint8)
    return Image.fromarray(np.stack([out_u8, out_u8, out_u8], axis=-1), mode="RGB")


def _probe_cuda_info() -> Tuple[str, float, float]:
    try:
        import torch

        if torch.cuda.is_available():
            free_b, total_b = torch.cuda.mem_get_info()
            return (
                torch.cuda.get_device_name(0),
                round(free_b / 1e9, 2),
                round(total_b / 1e9, 2),
            )
    except Exception:
        pass
    return ("CPU", 0.0, 0.0)


def _free_commit_gb() -> float:
    if os.name != "nt":
        return 99.0
    try:
        import ctypes

        class _MEMORYSTATUSEX(ctypes.Structure):
            _fields_ = [
                ("dwLength", ctypes.c_ulong),
                ("dwMemoryLoad", ctypes.c_ulong),
                ("ullTotalPhys", ctypes.c_ulonglong),
                ("ullAvailPhys", ctypes.c_ulonglong),
                ("ullTotalPageFile", ctypes.c_ulonglong),
                ("ullAvailPageFile", ctypes.c_ulonglong),
                ("ullTotalVirtual", ctypes.c_ulonglong),
                ("ullAvailVirtual", ctypes.c_ulonglong),
                ("ullAvailExtendedVirtual", ctypes.c_ulonglong),
            ]

        ms = _MEMORYSTATUSEX()
        ms.dwLength = ctypes.sizeof(_MEMORYSTATUSEX)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(ms)):
            return ms.ullAvailPageFile / 1e9
    except Exception:
        pass
    return 99.0


def _stream_safetensors_to_device(path: str, device: str = "cuda", dtype=None) -> Dict[str, object]:
    """Zero-mmap safetensors loader streaming one tensor at a time using a reusable scratch buffer.
    Prevents Windows commit-charge MemoryError when free system RAM/pagefile is tight."""
    import torch

    dtype_map = {
        "F16": torch.float16,
        "BF16": torch.bfloat16,
        "F32": torch.float32,
        "I64": torch.int64,
        "I32": torch.int32,
    }
    target_dtype = dtype if dtype is not None else torch.float16
    sd: Dict[str, object] = {}
    scratch = bytearray()
    with open(path, "rb") as f:
        hdr_len = struct.unpack("<Q", f.read(8))[0]
        hdr = json.loads(f.read(hdr_len).decode("utf-8"))
        data_base = 8 + hdr_len
        for k, meta in hdr.items():
            if k == "__metadata__":
                continue
            s, e = meta["data_offsets"]
            size = e - s
            if len(scratch) < size:
                scratch = bytearray(size)
            td = dtype_map[meta["dtype"]]
            f.seek(data_base + s)
            mv = memoryview(scratch)[:size]
            read_total = 0
            while read_total < size:
                n = f.readinto(mv[read_total:])
                if not n:
                    raise EOFError(f"Unexpected EOF reading tensor '{k}' from {path}")
                read_total += n
            t = torch.frombuffer(mv, dtype=td).reshape(meta["shape"])
            out_dt = target_dtype if td.is_floating_point else td
            sd[k] = t.to(device=device, dtype=out_dt, non_blocking=False)
            del t, mv
    del scratch
    return sd


def _resolve_local_snapshot(repo_id: str, allow_patterns: Optional[List[str]] = None) -> str:
    # Fast direct cache lookup first (avoids huggingface_hub IncompleteSnapshotError when we skipped .bin/README duplicates).
    hf_home = os.environ.get("HF_HUB_CACHE") or os.path.join(os.path.expanduser("~"), ".cache", "huggingface", "hub")
    snap_root = os.path.join(hf_home, "models--" + repo_id.replace("/", "--"), "snapshots")
    if os.path.isdir(snap_root):
        revs = [os.path.join(snap_root, d) for d in os.listdir(snap_root) if os.path.isdir(os.path.join(snap_root, d))]
        revs.sort(key=lambda p: os.path.getmtime(p), reverse=True)
        for rev in revs:
            has_cfg = os.path.isfile(os.path.join(rev, "config.json")) or os.path.isfile(os.path.join(rev, "model_index.json"))
            if has_cfg:
                return rev

    from huggingface_hub import snapshot_download

    return snapshot_download(repo_id=repo_id, allow_patterns=allow_patterns)


def _load_model_streaming(cls, model_dir: str, weights_filename: str, device: str, dtype, subfolder: Optional[str] = None):
    cfg_dir = os.path.join(model_dir, subfolder) if subfolder else model_dir
    cfg_path = os.path.join(cfg_dir, "config.json")
    w_path = os.path.join(cfg_dir, weights_filename)
    import torch

    with open(cfg_path, "r", encoding="utf-8") as f:
        cfg = json.load(f)
    with torch.device("meta"):
        model = cls.from_config(cfg) if hasattr(cls, "from_config") else cls(cfg)
    sd = _stream_safetensors_to_device(w_path, device=device, dtype=dtype)
    model.load_state_dict(sd, strict=False, assign=True)
    del sd
    for mod in model.modules():
        for bname, buf in list(mod._buffers.items()):
            if buf is not None and buf.is_meta:
                if bname == "position_ids":
                    mod._buffers[bname] = torch.arange(buf.shape[-1], device=device).reshape(buf.shape)
                else:
                    mod._buffers[bname] = torch.zeros(buf.shape, dtype=buf.dtype, device=device)
    return model


class MangaPipelineEngine:
    def __init__(self, model_id: str = DEFAULT_MODEL_ID) -> None:
        self.model_id = model_id
        self.mock_mode = os.environ.get("CROW_MANGA_SIDECAR_MOCK", "0") == "1"
        self._lock = threading.Lock()
        self._pipe = None
        self._face_pipe = None
        self._offload_mode = "two_stage_zero_mmap"
        self._loaded = False
        self._embed_cache: Dict[Tuple[str, str], Tuple[object, object, object, object]] = {}
        self._regional_state: Dict[str, object] = {
            "active": False,
            "left_embeds": None,
            "right_embeds": None,
            "bucket_w": 1024,
            "bucket_h": 1024,
            "split_x": 0.50,
            "feather": 0.08,
            "mask_cache": {},
        }

    @property
    def loaded(self) -> bool:
        return self._loaded or self.mock_mode

    def status(self) -> Dict[str, object]:
        dev, free_gb, total_gb = _probe_cuda_info()
        return {
            "status": "ok",
            "service": "crow-neural-manga-renderer",
            "model": self.model_id,
            "loaded": self.loaded,
            "mock": self.mock_mode,
            "device": "MOCK" if self.mock_mode else dev,
            "offloadMode": self._offload_mode,
            "vramFreeGb": free_gb,
            "vramTotalGb": total_gb,
            "freeCommitGb": round(_free_commit_gb(), 2),
            "cachedPrompts": len(self._embed_cache),
        }

    def _pick_weights(self, folder: str, preferred: List[str]) -> str:
        for name in preferred:
            if os.path.isfile(os.path.join(folder, name)):
                return name
        raise FileNotFoundError(f"No weights found in {folder} matching {preferred}")

    def encode_prompts_batch(self, items: List[Tuple[str, str]]) -> int:
        """Stage A (~1.6 GB peak): encode & cache missing (full_prompt, neg_prompt) pairs on CPU, then free CLIPs."""
        if self.mock_mode:
            for k in items:
                self._embed_cache[k] = (None, None, None, None)
            return len(items)

        with self._lock:
            missing: List[Tuple[str, str]] = []
            seen = set()
            for pair in items:
                if pair not in self._embed_cache and pair not in seen:
                    seen.add(pair)
                    missing.append(pair)
            if not missing:
                return 0

            import gc
            import math
            import torch
            from transformers import AutoConfig, CLIPTextModel, CLIPTextModelWithProjection, CLIPTokenizer

            use_cuda = torch.cuda.is_available()
            target_dev = "cuda" if use_cuda else "cpu"

            # Release Stage B denoise pipeline before loading CLIPs if Windows commit headroom is tight.
            if self._pipe is not None and _free_commit_gb() < 2.8:
                self._pipe = None
                self._face_pipe = None
                self._loaded = False
                gc.collect()
                if use_cuda:
                    torch.cuda.empty_cache()

            base_dir = _resolve_local_snapshot(self.model_id)
            tok1 = CLIPTokenizer.from_pretrained(base_dir, subfolder="tokenizer", local_files_only=True)
            tok2 = CLIPTokenizer.from_pretrained(base_dir, subfolder="tokenizer_2", local_files_only=True)

            def _load_clip(cls, subfolder: str):
                sub_dir = os.path.join(base_dir, subfolder)
                cfg = AutoConfig.from_pretrained(sub_dir, local_files_only=True)
                with torch.device("meta"):
                    m = cls(cfg)
                sd = _stream_safetensors_to_device(
                    os.path.join(sub_dir, "model.safetensors"), device=target_dev, dtype=torch.float16
                )
                model_keys = set(m.state_dict().keys())
                if sd and not (set(sd.keys()) & model_keys):
                    stripped = {(k[len("text_model."):] if k.startswith("text_model.") else k): v for k, v in sd.items()}
                    if set(stripped.keys()) & model_keys:
                        sd = stripped
                m.load_state_dict(sd, strict=False, assign=True)
                del sd
                meta_left = [n for n, p in m.named_parameters() if p.is_meta]
                if meta_left:
                    raise RuntimeError(f"{subfolder} still has meta params after load: {meta_left[:5]}")
                for mod in m.modules():
                    for bname, buf in list(mod._buffers.items()):
                        if buf is not None and buf.is_meta:
                            if bname == "position_ids":
                                mod._buffers[bname] = torch.arange(buf.shape[-1], device=target_dev).reshape(buf.shape)
                            else:
                                mod._buffers[bname] = torch.zeros(buf.shape, dtype=buf.dtype, device=target_dev)
                m.eval()
                return m

            te1 = _load_clip(CLIPTextModel, "text_encoder")
            te2 = _load_clip(CLIPTextModelWithProjection, "text_encoder_2")

            def _chunk_ids(tok, text: str, num_chunks: int):
                raw_ids = tok(
                    text,
                    add_special_tokens=False,
                    truncation=False,
                ).input_ids
                bos_id = tok.bos_token_id if tok.bos_token_id is not None else tok.cls_token_id
                eos_id = tok.eos_token_id if tok.eos_token_id is not None else tok.sep_token_id
                pad_id = tok.pad_token_id if tok.pad_token_id is not None else eos_id
                chunks = []
                for c in range(num_chunks):
                    piece = raw_ids[c * 75:(c + 1) * 75]
                    seq = [bos_id] + piece + [eos_id]
                    if len(seq) < 77:
                        seq += [pad_id] * (77 - len(seq))
                    chunks.append(seq[:77])
                return chunks

            def _encode_single(tok1_, tok2_, te1_, te2_, text: str, num_chunks: int):
                chunks1 = _chunk_ids(tok1_, text, num_chunks)
                chunks2 = _chunk_ids(tok2_, text, num_chunks)
                per_chunk = []
                pooled = None
                for c in range(num_chunks):
                    ids1 = torch.tensor([chunks1[c]], dtype=torch.long, device=target_dev)
                    ids2 = torch.tensor([chunks2[c]], dtype=torch.long, device=target_dev)
                    o1 = te1_(ids1, output_hidden_states=True)
                    h1 = o1.hidden_states[-2]
                    o2 = te2_(ids2, output_hidden_states=True)
                    h2 = o2.hidden_states[-2]
                    if c == 0:
                        pooled = o2.text_embeds if hasattr(o2, "text_embeds") else o2[0]
                    per_chunk.append(torch.cat([h1, h2], dim=-1))
                return torch.cat(per_chunk, dim=1), pooled

            with torch.inference_mode():
                for full_prompt, neg_prompt in missing:
                    max_len = max(
                        len(tok1(full_prompt, add_special_tokens=False, truncation=False).input_ids),
                        len(tok1(neg_prompt, add_special_tokens=False, truncation=False).input_ids),
                        len(tok2(full_prompt, add_special_tokens=False, truncation=False).input_ids),
                        len(tok2(neg_prompt, add_special_tokens=False, truncation=False).input_ids),
                    )
                    num_chunks = min(2, max(1, math.ceil(max_len / 75.0)))
                    pe, ppe = _encode_single(tok1, tok2, te1, te2, full_prompt, num_chunks)
                    npe, nppe = _encode_single(tok1, tok2, te1, te2, neg_prompt, num_chunks)
                    self._embed_cache[(full_prompt, neg_prompt)] = (
                        pe.detach().to(device="cpu", dtype=torch.float16),
                        npe.detach().to(device="cpu", dtype=torch.float16),
                        ppe.detach().to(device="cpu", dtype=torch.float16),
                        nppe.detach().to(device="cpu", dtype=torch.float16),
                    )
            del te1, te2, tok1, tok2
            gc.collect()
            if use_cuda:
                torch.cuda.empty_cache()
            return len(missing)

    def ensure_denoise_loaded(self) -> None:
        """Stage B (~5.8 GB peak): keep UNet + Dual ControlNet + fp16 VAE warm on CUDA with zero CLIP footprint."""
        if self.mock_mode or self._loaded:
            return
        with self._lock:
            if self._loaded:
                return
            import gc
            import torch
            from diffusers import (
                AutoencoderKL,
                ControlNetModel,
                EulerAncestralDiscreteScheduler,
                StableDiffusionXLControlNetImg2ImgPipeline,
                StableDiffusionXLControlNetPipeline,
                UNet2DConditionModel,
            )

            use_cuda = torch.cuda.is_available()
            target_dev = "cuda" if use_cuda else "cpu"

            vae_dir = _resolve_local_snapshot(DEFAULT_VAE_ID)
            dcn_dir = _resolve_local_snapshot(DEFAULT_DEPTH_CN_ID)
            ccn_dir = _resolve_local_snapshot(DEFAULT_CANNY_CN_ID)
            base_dir = _resolve_local_snapshot(self.model_id)
            scheduler = EulerAncestralDiscreteScheduler.from_pretrained(base_dir, subfolder="scheduler", local_files_only=True)

            unet_dir = os.path.join(base_dir, "unet")
            unet = _load_model_streaming(
                UNet2DConditionModel, base_dir,
                self._pick_weights(unet_dir, ["diffusion_pytorch_model.safetensors", "diffusion_pytorch_model.fp16.safetensors"]),
                device=target_dev, dtype=torch.float16, subfolder="unet",
            )
            gc.collect()
            depth_cn = _load_model_streaming(
                ControlNetModel, dcn_dir,
                self._pick_weights(dcn_dir, ["diffusion_pytorch_model.fp16.safetensors", "diffusion_pytorch_model.safetensors"]),
                device=target_dev, dtype=torch.float16,
            )
            canny_cn = _load_model_streaming(
                ControlNetModel, ccn_dir,
                self._pick_weights(ccn_dir, ["diffusion_pytorch_model.fp16.safetensors", "diffusion_pytorch_model.safetensors"]),
                device=target_dev, dtype=torch.float16,
            )
            vae = _load_model_streaming(
                AutoencoderKL, vae_dir,
                self._pick_weights(vae_dir, ["diffusion_pytorch_model.safetensors", "diffusion_pytorch_model.fp16.safetensors"]),
                device="cpu", dtype=torch.float16,
            )

            pipe = StableDiffusionXLControlNetPipeline(
                vae=vae,
                text_encoder=None,
                text_encoder_2=None,
                tokenizer=None,
                tokenizer_2=None,
                unet=unet,
                controlnet=[depth_cn, canny_cn],
                scheduler=scheduler,
            )
            # Share exact same GPU tensors with Face Detailer Img2Img pipeline (0 MB extra VRAM).
            face_pipe = StableDiffusionXLControlNetImg2ImgPipeline(
                vae=vae,
                text_encoder=None,
                text_encoder_2=None,
                tokenizer=None,
                tokenizer_2=None,
                unet=unet,
                controlnet=depth_cn,
                scheduler=scheduler,
            )
            # Install zero-VRAM spatial regional cross-attention ONLY on UNet attn2 (cross-attention).
            # Leave attn1 self-attention and both ControlNets on default AttnProcessor2_0 for unified lighting/ink.
            attn_procs = dict(pipe.unet.attn_processors)
            for k in list(attn_procs.keys()):
                if k.endswith("attn2.processor"):
                    attn_procs[k] = RegionalSDXLAttnProcessor(self._regional_state)
            pipe.unet.set_attn_processor(attn_procs)

            # Keep native PyTorch SDPA (Flash/MemEfficient) instead of legacy SlicedAttnProcessor (which disables SDPA and blows up VRAM via bmm).
            if hasattr(pipe, "vae"):
                pipe.vae.enable_slicing()
                pipe.vae.enable_tiling()
                if hasattr(pipe.vae, "tile_sample_min_size"):
                    pipe.vae.tile_sample_min_size = 512

            self._offload_mode = "two_stage_zero_mmap+sdpa+regional_attn2+face_detailer+vae_tile"
            gc.collect()
            if use_cuda:
                torch.cuda.empty_cache()
            self._pipe = pipe
            self._face_pipe = face_pipe
            self._loaded = True

    def ensure_loaded(self) -> None:
        self.ensure_denoise_loaded()

    def render_panel(
        self,
        prompt: str,
        style_preset: str,
        composite_img: Optional[Image.Image],
        depth_img: Optional[Image.Image],
        ink_img: Optional[Image.Image],
        negative_prompt_override: Optional[str],
        depth_scale: float,
        canny_scale: float,
        steps: Optional[int],
        guidance_scale: Optional[float],
        seed: int,
        output_width: int,
        output_height: int,
        depth_end: Optional[float] = None,
        canny_end: Optional[float] = None,
        regional_prompts: Optional[List[str]] = None,
        regional_split_x: float = 0.50,
        face_regions: Optional[List[Dict[str, object]]] = None,
    ) -> Dict[str, object]:
        t0 = time.perf_counter()
        preset_name, preset = resolve_preset(style_preset)
        ref_img = composite_img or ink_img or depth_img
        if ref_img is None:
            raise ValueError("At least one of composite_b64, ink_b64, or depth_b64 is required.")

        out_w = output_width if output_width > 0 else ref_img.width
        out_h = output_height if output_height > 0 else ref_img.height
        bw, bh = snap_sdxl_bucket(out_w, out_h)

        # Build clean structural conditioning images at target SDXL bucket resolution.
        depth_src = depth_img if depth_img is not None else ref_img
        canny_src = ink_img if ink_img is not None else (composite_img if composite_img is not None else ref_img)
        depth_cond = prepare_depth_condition(depth_src, (bw, bh))
        canny_cond = prepare_canny_condition(canny_src, (bw, bh))

        # Place style & quality tags FIRST so CLIP's 77-token limit never truncates manga/color style!
        pos_tags = str(preset["positive_suffix"])
        full_prompt = f"{pos_tags}, {prompt.strip()}" if prompt.strip() else pos_tags
        neg_prompt = (negative_prompt_override or "").strip() or str(preset["negative_prompt"])
        use_steps = int(steps) if (steps and steps > 0) else int(preset["default_steps"])
        use_cfg = float(guidance_scale) if (guidance_scale and guidance_scale > 0) else float(preset["default_cfg"])
        d_scale = float(np.clip(depth_scale, 0.0, 1.5))
        c_scale = float(np.clip(canny_scale, 0.0, 1.5))
        monochrome = bool(preset["monochrome"])

        use_depth_end = float(depth_end) if (depth_end is not None and depth_end > 0.0) else float(preset["depth_end"])
        use_canny_end = float(canny_end) if (canny_end is not None and canny_end > 0.0) else float(preset["canny_end"])
        use_depth_end = float(np.clip(use_depth_end, 0.1, 1.0))
        use_canny_end = float(np.clip(use_canny_end, 0.1, 1.0))

        clean_reg = [rp.strip() for rp in (regional_prompts or []) if rp and rp.strip()]
        use_regional = len(clean_reg) >= 2
        full_left = f"{pos_tags}, {clean_reg[0]}" if use_regional else ""
        full_right = f"{pos_tags}, {clean_reg[1]}" if use_regional else ""
        use_split_x = float(np.clip(regional_split_x, 0.2, 0.8))

        valid_faces: List[Dict[str, object]] = []
        for fr in (face_regions or []):
            box = fr.get("box")
            fp = str(fr.get("prompt") or "").strip()
            if isinstance(box, (list, tuple)) and len(box) == 4 and fp:
                x0, y0, x1, y1 = [float(np.clip(v, 0.0, 1.0)) for v in box]
                if (x1 - x0) > 0.03 and (y1 - y0) > 0.03:
                    valid_faces.append({
                        "box": [x0, y0, x1, y1],
                        "prompt": fp,
                        "full_prompt": f"{pos_tags}, {fp}",
                        "strength": float(np.clip(float(fr.get("strength", 0.52)), 0.15, 0.85)),
                        "seed": int(fr.get("seed", -1)),
                    })
        faces_refined = 0

        if self.mock_mode:
            base = ref_img.resize((bw, bh), Image.Resampling.BILINEAR).convert("RGB")
            edge_arr = np.array(canny_cond.convert("L"))
            base_arr = np.array(base, dtype=np.uint8)
            if monochrome:
                depth_arr = np.array(depth_cond.convert("L"), dtype=np.float32)
                tone = np.clip(240.0 - 0.35 * (255.0 - depth_arr), 40.0, 252.0).astype(np.uint8)
                tone = np.where(edge_arr > 40, 15, tone).astype(np.uint8)
                result = Image.fromarray(np.stack([tone, tone, tone], axis=-1), mode="RGB")
                result = apply_monochrome_manga_finish(result)
            else:
                # Vivid tinted mock proving color path distinct from monochrome path.
                grad_y = np.linspace(0, 1, bh, dtype=np.float32)[:, None]
                r = np.clip(base_arr[:, :, 0] * 0.6 + 100.0 * (1.0 - grad_y) + 40.0, 0, 255).astype(np.uint8)
                g = np.clip(base_arr[:, :, 1] * 0.6 + 55.0 * grad_y + 30.0, 0, 255).astype(np.uint8)
                b = np.clip(base_arr[:, :, 2] * 0.6 + 150.0 * grad_y + 60.0, 0, 255).astype(np.uint8)
                rgb = np.stack([r, g, b], axis=-1)
                rgb[edge_arr > 40] = (20, 18, 32)
                result = Image.fromarray(rgb, mode="RGB").filter(ImageFilter.SMOOTH)
                draw = ImageDraw.Draw(result)
                draw.rectangle([2, 2, bw - 3, bh - 3], outline=(20, 18, 32), width=3)
            if valid_faces:
                res_arr = np.array(result, dtype=np.float32)
                for vf in valid_faces:
                    x0, y0, x1, y1 = vf["box"]  # type: ignore[misc]
                    px0, py0 = int(round(x0 * bw)), int(round(y0 * bh))
                    px1, py1 = int(round(x1 * bw)), int(round(y1 * bh))
                    cw, ch = px1 - px0, py1 - py0
                    if cw >= 16 and ch >= 16:
                        crop = result.crop((px0, py0, px1, py1)).filter(ImageFilter.SHARPEN)
                        alpha = build_elliptical_feather_mask(cw, ch, 0.68)[:, :, None]
                        crop_arr = np.array(crop, dtype=np.float32)
                        res_arr[py0:py1, px0:px1] = crop_arr * alpha + res_arr[py0:py1, px0:px1] * (1.0 - alpha)
                        faces_refined += 1
                result = Image.fromarray(np.clip(res_arr, 0, 255).astype(np.uint8), mode="RGB")
            backend_name = "Mock Neural Manga Sidecar"
        else:
            # Stage A: encode & cache prompt embeds before Stage B UNet loads (keeps peak commit < 6 GB).
            encode_list = [(full_prompt, neg_prompt)]
            if use_regional:
                encode_list.append((full_left, neg_prompt))
                encode_list.append((full_right, neg_prompt))
            for vf in valid_faces:
                encode_list.append((str(vf["full_prompt"]), neg_prompt))
            self.encode_prompts_batch(encode_list)
            self.ensure_denoise_loaded()
            import gc
            import torch

            pe_cpu, npe_cpu, ppe_cpu, nppe_cpu = self._embed_cache[(full_prompt, neg_prompt)]
            with self._lock:
                use_seed = seed if seed >= 0 else 1100
                gen_device = "cuda" if torch.cuda.is_available() else "cpu"
                gen = torch.Generator(device=gen_device).manual_seed(use_seed)
                def _step_cb(_pipe, step_idx, _t, cb_kwargs):
                    if torch.cuda.is_available() and (step_idx + 1) % 6 == 0:
                        torch.cuda.empty_cache()
                    return cb_kwargs

                def _decode_latents_safe(latents_t):
                    scaled_l = latents_t / self._pipe.vae.config.scaling_factor
                    dec_ok = False
                    img_arr = None
                    if torch.cuda.is_available():
                        try:
                            free_b, _ = torch.cuda.mem_get_info()
                            if free_b > int(1.5 * 1024**3):
                                self._pipe.vae.to(device=gen_device, dtype=torch.float16)
                                dec = self._pipe.vae.decode(scaled_l, return_dict=False)[0]
                                img_t = ((dec[0].detach().float() * 0.5 + 0.5).clamp(0.0, 1.0))
                                img_arr = (img_t * 255.0).round().to(torch.uint8).permute(1, 2, 0).cpu().numpy()
                                del dec, img_t
                                dec_ok = True
                        except RuntimeError:
                            if torch.cuda.is_available():
                                torch.cuda.empty_cache()
                            dec_ok = False
                        finally:
                            self._pipe.vae.to(device="cpu", dtype=torch.float16)
                            if torch.cuda.is_available():
                                torch.cuda.empty_cache()
                    if not dec_ok:
                        self._pipe.vae.to(device="cpu", dtype=torch.float32)
                        dec_t = self._pipe.vae.decode(
                            scaled_l.to(device="cpu", dtype=torch.float32), return_dict=False
                        )[0]
                        img_t = ((dec_t[0].detach() * 0.5 + 0.5).clamp(0.0, 1.0))
                        img_arr = (img_t * 255.0).round().to(torch.uint8).permute(1, 2, 0).numpy()
                        del dec_t, img_t
                        self._pipe.vae.to(device="cpu", dtype=torch.float16)
                    del scaled_l
                    return img_arr

                with torch.inference_mode():
                    if use_regional:
                        le_cpu, _, _, _ = self._embed_cache[(full_left, neg_prompt)]
                        re_cpu, _, _, _ = self._embed_cache[(full_right, neg_prompt)]
                        self._regional_state["left_embeds"] = le_cpu.to(device=gen_device, dtype=torch.float16)
                        self._regional_state["right_embeds"] = re_cpu.to(device=gen_device, dtype=torch.float16)
                        self._regional_state["bucket_w"] = bw
                        self._regional_state["bucket_h"] = bh
                        self._regional_state["split_x"] = use_split_x
                        self._regional_state["feather"] = 0.08
                        self._regional_state["mask_cache"].clear()  # type: ignore[union-attr]
                        self._regional_state["active"] = True
                    try:
                        pipe_out = None
                        for attempt in range(2):
                            try:
                                gen = torch.Generator(device=gen_device).manual_seed(use_seed)
                                pipe_out = self._pipe(
                                    prompt_embeds=pe_cpu.to(device=gen_device, dtype=torch.float16),
                                    negative_prompt_embeds=npe_cpu.to(device=gen_device, dtype=torch.float16),
                                    pooled_prompt_embeds=ppe_cpu.to(device=gen_device, dtype=torch.float16),
                                    negative_pooled_prompt_embeds=nppe_cpu.to(device=gen_device, dtype=torch.float16),
                                    image=[depth_cond, canny_cond],
                                    controlnet_conditioning_scale=[d_scale, c_scale],
                                    control_guidance_end=[use_depth_end, use_canny_end],
                                    num_inference_steps=use_steps,
                                    guidance_scale=use_cfg,
                                    width=bw,
                                    height=bh,
                                    generator=gen,
                                    output_type="latent",
                                    callback_on_step_end=_step_cb,
                                )
                                break
                            except RuntimeError:
                                pipe_out = None
                                gc.collect()
                                if torch.cuda.is_available():
                                    torch.cuda.empty_cache()
                                if attempt == 1:
                                    raise
                    finally:
                        self._regional_state["active"] = False
                        self._regional_state["left_embeds"] = None
                        self._regional_state["right_embeds"] = None
                        self._regional_state["mask_cache"].clear()  # type: ignore[union-attr]
                    latents = pipe_out.images
                    del pipe_out
                    if torch.cuda.is_available():
                        torch.cuda.empty_cache()

                    img_u8 = _decode_latents_safe(latents)
                    del latents
                    result = Image.fromarray(img_u8, mode="RGB")

                    # Zero-VRAM 3D-Exact Per-Character Face Detailer (solo cross-attention, cosine elliptical feather).
                    if valid_faces and self._face_pipe is not None:
                        res_arr = np.array(result, dtype=np.float32)
                        for fi, vf in enumerate(valid_faces):
                            x0, y0, x1, y1 = vf["box"]  # type: ignore[misc]
                            px0 = max(0, min(bw - 1, int(round(x0 * bw))))
                            py0 = max(0, min(bh - 1, int(round(y0 * bh))))
                            px1 = max(px0 + 1, min(bw, int(round(x1 * bw))))
                            py1 = max(py0 + 1, min(bh, int(round(y1 * bh))))
                            cw, ch = px1 - px0, py1 - py0
                            if cw < 32 or ch < 32:
                                continue
                            crop_img = result.crop((px0, py0, px1, py1)).resize((768, 768), Image.Resampling.LANCZOS)
                            crop_depth = depth_cond.crop((px0, py0, px1, py1)).resize((768, 768), Image.Resampling.LANCZOS)
                            fpe_cpu, fnpe_cpu, fppe_cpu, fnppe_cpu = self._embed_cache[(str(vf["full_prompt"]), neg_prompt)]
                            f_seed = int(vf["seed"])
                            if f_seed < 0:
                                f_seed = use_seed + 700 + fi * 17
                            f_strength = float(vf["strength"])
                            try:
                                f_out = None
                                for f_attempt in range(2):
                                    try:
                                        if torch.cuda.is_available():
                                            free_b, _ = torch.cuda.mem_get_info()
                                            if free_b > int(1.8 * 1024**3):
                                                self._pipe.vae.to(device=gen_device, dtype=torch.float16)
                                            else:
                                                self._pipe.vae.to(device="cpu", dtype=torch.float32)
                                        else:
                                            self._pipe.vae.to(device="cpu", dtype=torch.float32)
                                        # Encode crop image cleanly via VAE dtype match
                                        vae_dt = next(self._pipe.vae.parameters()).dtype
                                        vae_dv = next(self._pipe.vae.parameters()).device
                                        crop_np = np.array(crop_img, dtype=np.float32) / 127.5 - 1.0
                                        crop_t = torch.from_numpy(crop_np).permute(2, 0, 1).unsqueeze(0).to(device=vae_dv, dtype=vae_dt)
                                        init_lat = self._pipe.vae.encode(crop_t).latent_dist.sample(
                                            torch.Generator(device=str(vae_dv)).manual_seed(f_seed)
                                        ) * self._pipe.vae.config.scaling_factor
                                        init_lat = init_lat.to(device=gen_device, dtype=torch.float16)
                                        del crop_t
                                        self._pipe.vae.to(device="cpu", dtype=torch.float16)
                                        if torch.cuda.is_available():
                                            torch.cuda.empty_cache()

                                        f_steps = 20
                                        self._face_pipe.scheduler.set_timesteps(f_steps, device=gen_device)
                                        f_timesteps, _ = self._face_pipe.get_timesteps(f_steps, f_strength, gen_device)
                                        f_latent_ts = f_timesteps[:1]
                                        fgen = torch.Generator(device=gen_device).manual_seed(f_seed)
                                        f_noise = torch.randn(init_lat.shape, generator=fgen, device=gen_device, dtype=torch.float16)
                                        noisy_lat = self._face_pipe.scheduler.add_noise(init_lat, f_noise, f_latent_ts)
                                        del init_lat, f_noise
                                        self._regional_state["active"] = False
                                        f_out = self._face_pipe(
                                            image=crop_img,
                                            latents=noisy_lat,
                                            control_image=crop_depth,
                                            prompt_embeds=fpe_cpu.to(device=gen_device, dtype=torch.float16),
                                            negative_prompt_embeds=fnpe_cpu.to(device=gen_device, dtype=torch.float16),
                                            pooled_prompt_embeds=fppe_cpu.to(device=gen_device, dtype=torch.float16),
                                            negative_pooled_prompt_embeds=fnppe_cpu.to(device=gen_device, dtype=torch.float16),
                                            strength=f_strength,
                                            num_inference_steps=f_steps,
                                            guidance_scale=use_cfg,
                                            controlnet_conditioning_scale=0.35,
                                            control_guidance_end=0.60,
                                            generator=fgen,
                                            output_type="latent",
                                            callback_on_step_end=_step_cb,
                                        )
                                        del noisy_lat
                                        break
                                    except RuntimeError:
                                        f_out = None
                                        self._pipe.vae.to(device="cpu", dtype=torch.float16)
                                        gc.collect()
                                        if torch.cuda.is_available():
                                            torch.cuda.empty_cache()
                                        if f_attempt == 1:
                                            raise
                                if f_out is not None:
                                    f_lat = f_out.images
                                    del f_out
                                    if torch.cuda.is_available():
                                        torch.cuda.empty_cache()
                                    f_u8 = _decode_latents_safe(f_lat)
                                    del f_lat
                                    f_pil = Image.fromarray(f_u8, mode="RGB").resize((cw, ch), Image.Resampling.LANCZOS)
                                    alpha = build_elliptical_feather_mask(cw, ch, 0.58)[:, :, None]
                                    f_arr = np.array(f_pil, dtype=np.float32)
                                    res_arr[py0:py1, px0:px1] = f_arr * alpha + res_arr[py0:py1, px0:px1] * (1.0 - alpha)
                                    faces_refined += 1
                            except Exception:
                                traceback.print_exc()
                            finally:
                                self._pipe.vae.to(device="cpu", dtype=torch.float16)
                                if torch.cuda.is_available():
                                    torch.cuda.empty_cache()
                        if faces_refined > 0:
                            result = Image.fromarray(np.clip(res_arr, 0, 255).astype(np.uint8), mode="RGB")

                gc.collect()
                if torch.cuda.is_available():
                    torch.cuda.empty_cache()
                if monochrome:
                    result = apply_monochrome_manga_finish(result)
            backend_name = "Animagine XL 4.0 + Dual ControlNet"

        if result.size != (out_w, out_h):
            result = result.resize((out_w, out_h), Image.Resampling.LANCZOS)

        elapsed_ms = int((time.perf_counter() - t0) * 1000.0)
        return {
            "image_b64": encode_pil_png_b64(result),
            "backend": backend_name,
            "preset": preset_name,
            "bucket": [bw, bh],
            "outputSize": [out_w, out_h],
            "controlGuidanceEnd": [use_depth_end, use_canny_end],
            "regionalMode": bool(use_regional),
            "facesRefined": int(faces_refined),
            "offloadMode": self._offload_mode,
            "elapsedMs": elapsed_ms,
        }


class PreparePromptItem(BaseModel):
    prompt: str = ""
    style_preset: str = "Shonen Jump B&W"
    negative_prompt: Optional[str] = None


class PreparePromptsRequest(BaseModel):
    items: List[PreparePromptItem] = Field(default_factory=list)


class FaceDetailRegionModel(BaseModel):
    box: List[float]
    prompt: str = ""
    strength: float = Field(default=0.52, ge=0.15, le=0.85)
    seed: int = -1


class RenderPanelRequest(BaseModel):
    prompt: str = ""
    negative_prompt: Optional[str] = None
    style_preset: str = "Shonen Jump B&W"
    composite_b64: Optional[str] = None
    depth_b64: Optional[str] = None
    ink_b64: Optional[str] = None
    openpose_b64: Optional[str] = None
    depth_scale: float = Field(default=0.55, ge=0.0, le=1.5)
    canny_scale: float = Field(default=0.45, ge=0.0, le=1.5)
    depth_end: Optional[float] = Field(default=None, ge=0.1, le=1.0)
    canny_end: Optional[float] = Field(default=None, ge=0.1, le=1.0)
    regional_prompts: Optional[List[str]] = None
    regional_split_x: float = Field(default=0.50, ge=0.2, le=0.8)
    face_regions: Optional[List[FaceDetailRegionModel]] = None
    steps: Optional[int] = Field(default=None, ge=1, le=60)
    guidance_scale: Optional[float] = Field(default=None, ge=1.0, le=15.0)
    seed: int = -1
    output_width: int = 0
    output_height: int = 0


def create_app(engine: Optional[MangaPipelineEngine] = None) -> FastAPI:
    eng = engine or MangaPipelineEngine()
    app = FastAPI(title="Crow Studio Neural Manga Renderer", version="13.0")

    @app.get("/health")
    def health() -> Dict[str, object]:
        return eng.status()

    @app.get("/presets")
    def presets() -> Dict[str, object]:
        return {
            "presets": [
                {
                    "name": k,
                    "monochrome": bool(v["monochrome"]),
                    "defaultSteps": int(v["default_steps"]),
                    "defaultCfg": float(v["default_cfg"]),
                    "defaultDepthScale": float(v["default_depth_scale"]),
                    "defaultCannyScale": float(v["default_canny_scale"]),
                }
                for k, v in STYLE_PRESETS.items()
            ]
        }

    @app.post("/prepare-prompts")
    def prepare_prompts(req: PreparePromptsRequest) -> Dict[str, object]:
        try:
            pairs: List[Tuple[str, str]] = []
            for it in req.items:
                _, preset = resolve_preset(it.style_preset)
                pos_tags = str(preset["positive_suffix"])
                full_p = f"{pos_tags}, {it.prompt.strip()}" if it.prompt.strip() else pos_tags
                neg_p = (it.negative_prompt or "").strip() or str(preset["negative_prompt"])
                pairs.append((full_p, neg_p))
            encoded = eng.encode_prompts_batch(pairs)
            return {"status": "ok", "encoded": encoded, "cachedTotal": len(eng._embed_cache)}
        except Exception as exc:
            traceback.print_exc()
            raise HTTPException(status_code=500, detail=f"Prepare prompts failed: {exc}") from exc

    @app.post("/render-panel")
    def render_panel(req: RenderPanelRequest) -> Dict[str, object]:
        try:
            comp_img = decode_b64_image(req.composite_b64)
            depth_img = decode_b64_image(req.depth_b64)
            ink_img = decode_b64_image(req.ink_b64)
            return eng.render_panel(
                prompt=req.prompt,
                style_preset=req.style_preset,
                composite_img=comp_img,
                depth_img=depth_img,
                ink_img=ink_img,
                negative_prompt_override=req.negative_prompt,
                depth_scale=req.depth_scale,
                canny_scale=req.canny_scale,
                steps=req.steps,
                guidance_scale=req.guidance_scale,
                seed=req.seed,
                output_width=req.output_width,
                output_height=req.output_height,
                depth_end=req.depth_end,
                canny_end=req.canny_end,
                regional_prompts=req.regional_prompts,
                regional_split_x=req.regional_split_x,
                face_regions=[fr.model_dump() for fr in req.face_regions] if req.face_regions else None,
            )
        except ValueError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc
        except Exception as exc:
            traceback.print_exc()
            raise HTTPException(status_code=500, detail=f"Render failed: {exc}") from exc

    return app


app = create_app()


def main() -> None:
    parser = argparse.ArgumentParser(description="Crow Studio RTX Neural Manga Renderer Sidecar")
    parser.add_argument("--host", default=DEFAULT_HOST)
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--model", default=DEFAULT_MODEL_ID)
    parser.add_argument("--preload", action="store_true", help="Preload SDXL + ControlNets before serving")
    args = parser.parse_args()

    eng = MangaPipelineEngine(model_id=args.model)
    if args.preload and not eng.mock_mode:
        eng.ensure_loaded()
    srv_app = create_app(eng)

    import uvicorn

    uvicorn.run(srv_app, host=args.host, port=args.port, log_level="info")


if __name__ == "__main__":
    main()
