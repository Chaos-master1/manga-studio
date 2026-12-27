"""External independent verification of Crow Studio exported PNG/TIFF/PDF files.

Uses Pillow (libtiff/PNG decoder), pypdf (PDF structure/boxes), and pymupdf (MuPDF rendering).
Never trusts the producer's own comments or self-reports.

Usage: python scripts/verify_exports.py <export_sample_dir>
"""

import os
import sys
import traceback


def fail(msg: str) -> None:
    raise AssertionError(msg)


def approx(a: float, b: float, tol: float) -> bool:
    return abs(float(a) - float(b)) <= tol


def check_pngs(d: str) -> None:
    from PIL import Image, ImageChops

    expected_size = (3000, 4299)  # 127mm x 182mm at 600 DPI
    for fname in ("rgb_page.png", "gray_page.png"):
        path = os.path.join(d, fname)
        if not os.path.isfile(path):
            fail(f"Missing PNG {fname}")
        with Image.open(path) as im:
            im.load()
            if im.format != "PNG":
                fail(f"{fname} format is {im.format}, expected PNG")
            if im.size != expected_size:
                fail(f"{fname} pixel size {im.size} != {expected_size}")
            dpi = im.info.get("dpi")
            if not dpi:
                fail(f"{fname} has no DPI metadata (pHYs missing): {im.info}")
            if not (approx(dpi[0], 600, 1.0) and approx(dpi[1], 600, 1.0)):
                fail(f"{fname} DPI metadata wrong: {dpi} (expected ~600)")
            rgb = im.convert("RGB")
            # Check neutrality across ALL channel pairs (R-G, R-B, G-B).
            r, g, b = rgb.split()
            rg_max = ImageChops.difference(r, g).getextrema()[1]
            rb_max = ImageChops.difference(r, b).getextrema()[1]
            gb_max = ImageChops.difference(g, b).getextrema()[1]
            chroma_max = max(rg_max, rb_max, gb_max)
            # Warm dark ink #1a1410 has delta~6-10; burned red/blue guide lines have delta >= 127.
            if chroma_max > 20:
                fail(f"{fname} contains strong colored guide pixels (max channel delta={chroma_max}) — bleed guides burned into export")
            extrema = rgb.convert("L").getextrema()
            if extrema[0] > 100:
                fail(f"{fname} appears blank (min luminance {extrema[0]})")
    print("verify_exports: PNG pHYs 600 DPI + zero colored guide pixels + non-blank OK")


def check_tiffs(d: str) -> None:
    from PIL import Image

    expected_size = (3000, 4299)
    specs = (
        ("gray_600.tif", "L", 600),
        ("rgb_600.tif", "RGB", 600),
        ("cmyk_600.tif", "CMYK", 600),
    )
    for fname, expected_mode, expected_dpi in specs:
        path = os.path.join(d, fname)
        if not os.path.isfile(path):
            fail(f"Missing TIFF {fname}")
        with Image.open(path) as im:
            im.load()  # forces libtiff strip decode — fails on any bad StripOffsets/ByteCounts/Deflate
            if im.format != "TIFF":
                fail(f"{fname} format {im.format} != TIFF")
            if im.size != expected_size:
                fail(f"{fname} size {im.size} != {expected_size}")
            if im.mode != expected_mode:
                fail(f"{fname} mode {im.mode} != {expected_mode}")
            dpi = im.info.get("dpi")
            if not dpi or not (approx(dpi[0], expected_dpi, 0.5) and approx(dpi[1], expected_dpi, 0.5)):
                fail(f"{fname} DPI metadata {dpi} != {expected_dpi}")
            if im.mode == "CMYK":
                c_ch = im.getchannel("C")
                m_ch = im.getchannel("M")
                y_ch = im.getchannel("Y")
                k_ch = im.getchannel("K")
                k_ext = k_ch.getextrema()
                c_ext = c_ch.getextrema()
                m_ext = m_ch.getextrema()
                y_ext = y_ch.getextrema()
                if k_ext[1] < 200:
                    fail(f"{fname} black line work not separated into K channel (max K={k_ext[1]})")
                if c_ext[0] > 10 or m_ext[0] > 10 or y_ext[0] > 10:
                    fail(f"{fname} CMYK minimum C/M/Y nonzero ({c_ext}, {m_ext}, {y_ext}) — neutral paper carries tint")
                # Spot-check dark black pixels (K > 100): warm dark ink may map to neutral rich black,
                # so ensure chromatic imbalance max(C,M,Y) - min(C,M,Y) stays low.
                c_data = c_ch.tobytes()
                m_data = m_ch.tobytes()
                y_data = y_ch.tobytes()
                k_data = k_ch.tobytes()
                dark_checked = 0
                for idx in range(0, len(k_data), 97):
                    if k_data[idx] > 100:
                        dark_checked += 1
                        spread = max(c_data[idx], m_data[idx], y_data[idx]) - min(c_data[idx], m_data[idx], y_data[idx])
                        if spread > 45:
                            fail(f"{fname} dark K pixel (K={k_data[idx]}) has chromatic CMY spread={spread} ({c_data[idx]},{m_data[idx]},{y_data[idx]})")
                if dark_checked == 0:
                    fail(f"{fname} had zero dark K>100 pixels during spot-check")
            else:
                l_ext = im.convert("L").getextrema()
                if l_ext[0] > 100:
                    fail(f"{fname} blank (min luminance {l_ext[0]})")
    print("verify_exports: TIFF L/RGB/CMYK modes, sizes, exact 600 DPI, libtiff decode, K-only black OK")


def check_pdfs(d: str) -> None:
    from pypdf import PdfReader
    import pymupdf

    expected_w_pt = 127.0 * 72.0 / 25.4
    expected_h_pt = 182.0 * 72.0 / 25.4

    for fname, direction in (("multi_rtl.pdf", "/R2L"), ("multi_ltr.pdf", "/L2R")):
        path = os.path.join(d, fname)
        if not os.path.isfile(path):
            fail(f"Missing PDF {fname}")
        reader = PdfReader(path)
        if len(reader.pages) != 3:
            fail(f"{fname} page count {len(reader.pages)} != 3 (expected one 3-page document)")
        for idx, page in enumerate(reader.pages):
            mb, tb, bb = page.mediabox, page.trimbox, page.bleedbox
            if not (approx(mb.width, expected_w_pt, 0.5) and approx(mb.height, expected_h_pt, 0.5)):
                fail(f"{fname} page {idx} MediaBox {mb} != {expected_w_pt:.3f}x{expected_h_pt:.3f} pt")
            if not (approx(tb.width, expected_w_pt, 0.5) and approx(tb.height, expected_h_pt, 0.5)):
                fail(f"{fname} page {idx} TrimBox {tb} wrong")
            if bb is None or float(bb.width) <= 0:
                fail(f"{fname} page {idx} missing BleedBox")
        root = reader.trailer["/Root"]
        vp_ref = root.get("/ViewerPreferences")
        if vp_ref is None:
            fail(f"{fname} missing /ViewerPreferences")
        vp = vp_ref.get_object()
        if vp.get("/Direction") != direction:
            fail(f"{fname} /Direction is {vp.get('/Direction')!r}, expected {direction!r}")

        with open(path, "rb") as fh:
            raw = fh.read()
        if b"/DCTDecode" in raw:
            fail(f"{fname} embeds lossy JPEG (/DCTDecode) — halftone ringing risk")

        doc = pymupdf.open(path)
        if doc.page_count != 3:
            fail(f"{fname} MuPDF page_count {doc.page_count} != 3")
        for i in range(3):
            pix = doc[i].get_pixmap(dpi=72)
            if pix.width < 200 or pix.height < 300:
                fail(f"{fname} MuPDF render size too small {pix.width}x{pix.height}")
            samples = pix.samples
            dark = sum(1 for j in range(0, len(samples), 11) if samples[j] < 120)
            if dark < 50:
                fail(f"{fname} MuPDF page {i} rendered nearly blank (dark samples {dark})")
        doc.close()

    # CMYK PDF check: 3 pages, boxes, OutputIntents, no DCT, MuPDF renders CMYK properly with dark black lines
    cmyk_path = os.path.join(d, "cmyk_3page.pdf")
    if not os.path.isfile(cmyk_path):
        fail("Missing cmyk_3page.pdf")
    r_cmyk = PdfReader(cmyk_path)
    if len(r_cmyk.pages) != 3:
        fail(f"cmyk_3page.pdf page count {len(r_cmyk.pages)} != 3")
    for idx, page in enumerate(r_cmyk.pages):
        mb, tb, bb = page.mediabox, page.trimbox, page.bleedbox
        if not (approx(mb.width, expected_w_pt, 0.5) and approx(mb.height, expected_h_pt, 0.5)):
            fail(f"cmyk_3page.pdf page {idx} MediaBox {mb} wrong")
        if not (approx(tb.width, expected_w_pt, 0.5) and approx(tb.height, expected_h_pt, 0.5)):
            fail(f"cmyk_3page.pdf page {idx} TrimBox {tb} wrong")
        if bb is None or float(bb.width) <= 0:
            fail(f"cmyk_3page.pdf page {idx} missing BleedBox")
    cmyk_root = r_cmyk.trailer["/Root"]
    oi = cmyk_root.get("/OutputIntents")
    if oi is None or len(oi.get_object()) == 0:
        fail("cmyk_3page.pdf missing /OutputIntents ICC profile")
    with open(cmyk_path, "rb") as fh:
        if b"/DCTDecode" in fh.read():
            fail("cmyk_3page.pdf contains lossy /DCTDecode images")
    cdoc = pymupdf.open(cmyk_path)
    if cdoc.page_count != 3:
        fail("cmyk_3page.pdf MuPDF page_count != 3")
    pix = cdoc[0].get_pixmap(dpi=72)
    dark = sum(1 for j in range(0, len(pix.samples), 3) if pix.samples[j] < 120)
    if dark < 50:
        fail(f"CMYK PDF rendered via MuPDF lacks black ink (dark samples {dark}) — possible CMYK inversion")
    cdoc.close()
    print("verify_exports: PDFs 1-file/3-page, MediaBox/TrimBox/BleedBox, R2L & L2L, lossless, MuPDF render (Gray/RGB & CMYK) OK")


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("Usage: python scripts/verify_exports.py <dir>", file=sys.stderr)
        return 2
    d = argv[1]
    try:
        check_pngs(d)
        check_tiffs(d)
        check_pdfs(d)
        print("verify_exports: ALL EXTERNAL CHECKS PASSED")
        return 0
    except Exception as exc:
        print(f"verify_exports: FAILED -> {exc}", file=sys.stderr)
        traceback.print_exc()
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
