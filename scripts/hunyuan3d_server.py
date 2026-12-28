#!/usr/bin/env python3
"""Local Gradio server for Crow Studio's local prop_to_3d_glb gateway.

Serves a two-input Gradio queue app (image + prompt -> .glb) compatible with
crow::buildGradioQueueJoinPayload() (fn_index 0, join data [imageDataUri, prompt]).
Requires the Tencent Hunyuan3D-2 repo on PYTHONPATH and its Python deps; runs
Hunyuan3D-2mini DiT turbo shape generation (no texture synthesis).

Usage:
  set PYTHONPATH=C:\\starred-full\\languages\\Tencent-Hunyuan\\Hunyuan3D-2
  python scripts/hunyuan3d_server.py --port 7860 --steps 5 --octree 256
"""

import argparse
import hashlib
import os
import tempfile
import uuid

import gradio as gr
import torch
from PIL import Image

from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--model_path", default="tencent/Hunyuan3D-2mini")
    ap.add_argument("--subfolder", default="hunyuan3d-dit-v2-mini-turbo")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=7860)
    ap.add_argument("--device", default="cuda")
    ap.add_argument("--steps", type=int, default=5)
    ap.add_argument("--octree", type=int, default=256)
    args = ap.parse_args()

    pipeline = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained(
        args.model_path,
        subfolder=args.subfolder,
        use_safetensors=True,
        device=args.device,
    )

    rembg = None
    try:
        from hy3dgen.rembg import BackgroundRemover

        rembg = BackgroundRemover()
    except Exception as e:
        print("rembg unavailable, using raw image:", e, flush=True)

    out_dir = os.path.join(tempfile.gettempdir(), "crow_hunyuan3d_out")
    os.makedirs(out_dir, exist_ok=True)

    def generate(image_path, prompt):
        if not image_path:
            raise gr.Error("image is required")
        image = Image.open(image_path)
        if rembg is not None:
            try:
                image = rembg(image.convert("RGB"))
            except Exception as e:
                print("rembg failed, using raw image:", e, flush=True)
        image = image.convert("RGBA")
        seed = (
            int(hashlib.sha256((prompt or "").encode("utf-8")).hexdigest()[:8], 16)
            % 100000
            if prompt
            else 1234
        )
        mesh = pipeline(
            image=image,
            num_inference_steps=args.steps,
            octree_resolution=args.octree,
            num_chunks=20000,
            generator=torch.manual_seed(seed),
            output_type="trimesh",
        )[0]
        out_path = os.path.join(out_dir, f"prop_{uuid.uuid4().hex[:12]}.glb")
        mesh.export(out_path)
        if torch.cuda.is_available():
            torch.cuda.empty_cache()
        return out_path

    with gr.Blocks(title="Crow Studio local Hunyuan3D prop server") as demo:
        im = gr.Image(type="filepath", label="Image")
        tb = gr.Textbox(label="Prompt")
        btn = gr.Button("Generate")
        out = gr.File(label="GLB")
        btn.click(generate, inputs=[im, tb], outputs=out, api_name="generate")

    demo.queue().launch(
        server_name=args.host, server_port=args.port, share=False, show_error=True
    )


if __name__ == "__main__":
    main()
