#!/usr/bin/env python3
"""Crow Studio manga OCR sidecar bridge.

Input contract:
  --manifest <manifest.json>   {"crops": ["path/to/crop_0.png", ...]}
Output contract (parsed by src/ai/MangaOcrEngine.cpp):
  --out <result.json>          {"texts": ["...", ...]}

Supports either:
  1. --backend-cmd "<cmd>" (or env CROW_OCR_BACKEND_CMD) with {manifest} and {out}
     placeholders (safely quoted for paths with spaces).
  2. The optional `manga_ocr` package (MangaOcr) if installed in the user's Python env.
"""

import argparse
import json
import os
import shlex
import subprocess
import sys


def write_out(path, obj):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f, ensure_ascii=False)


def _quote_arg(path):
    if os.name == "nt":
        return '"' + str(path).replace('"', '\\"') + '"'
    return shlex.quote(str(path))


def _substitute_placeholder(cmd, token, value):
    for q in ('"', "'"):
        wrapped = q + token + q
        if wrapped in cmd:
            return cmd.replace(wrapped, _quote_arg(value))
    return cmd.replace(token, _quote_arg(value))


def main():
    ap = argparse.ArgumentParser(description="Crow Studio manga OCR sidecar bridge")
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--backend-cmd", default=os.environ.get("CROW_OCR_BACKEND_CMD", ""))
    args = ap.parse_args()

    try:
        with open(args.manifest, "r", encoding="utf-8") as f:
            manifest = json.load(f)
        crops = list(manifest.get("crops") or [])
    except Exception as e:
        write_out(args.out, {"error": f"invalid manifest: {e}"})
        return 2

    if args.backend_cmd:
        if "{manifest}" not in args.backend_cmd or "{out}" not in args.backend_cmd:
            write_out(
                args.out,
                {"error": "--backend-cmd must include {manifest} and {out} placeholders"},
            )
            return 2
        rendered = _substitute_placeholder(args.backend_cmd, "{manifest}", args.manifest)
        rendered = _substitute_placeholder(rendered, "{out}", args.out)
        proc = subprocess.run(rendered, shell=True, timeout=180)
        if proc.returncode != 0:
            write_out(args.out, {"error": f"backend cmd exited {proc.returncode}"})
            return 2
        return 0

    try:
        from manga_ocr import MangaOcr  # type: ignore
    except Exception:
        write_out(
            args.out,
            {
                "error": (
                    "No OCR backend installed. Install manga-ocr (`pip install manga-ocr`) "
                    "or set CROW_OCR_BACKEND_CMD / run a local Ollama vision model."
                )
            },
        )
        return 2

    mocr = MangaOcr()
    texts = []
    for crop_path in crops:
        if not os.path.isfile(crop_path):
            texts.append("")
            continue
        texts.append(str(mocr(crop_path)).strip())
    write_out(args.out, {"texts": texts})
    return 0


if __name__ == "__main__":
    sys.exit(main())
