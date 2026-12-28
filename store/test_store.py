"""Automated tests for the Crow Asset Store FastAPI backend & .crowpack verification."""

from __future__ import annotations

import io
import os
import sys
import tempfile
import zipfile
from pathlib import Path

TMP_DIR = tempfile.mkdtemp(prefix="crow_store_test_")
os.environ["CROW_STORE_DATA_DIR"] = TMP_DIR
os.environ["CROW_STORE_SECRET"] = "test-secret-key-for-crow-store-1234567890"

sys.path.insert(0, str(Path(__file__).resolve().parent))

from fastapi.testclient import TestClient  # noqa: E402
from seed_packs import build_signed_crowpack_bytes, verify_crowpack_bytes  # noqa: E402
import server  # noqa: E402


def main() -> int:
    with TestClient(server.app) as client:
        # 1. Health & 8 seeded packs
        r = client.get("/api/v1/health")
        assert r.status_code == 200, r.text
        h = r.json()
        assert h["status"] == "ok" and h["assetCount"] == 8, h

        # 2. Storefront HTML
        r = client.get("/")
        assert r.status_code == 200 and "CROW ASSET STORE" in r.text

        # 3. Catalog filtering & sorting
        r = client.get("/api/v1/assets?category=tone")
        assert r.status_code == 200 and r.json()["total"] == 1
        r = client.get("/api/v1/assets?q=G-Pen&sort=rating")
        assert r.status_code == 200 and r.json()["total"] == 1
        tone_id = "crow-seinen-screentones"

        # 4. Thumbnail & download counter increment
        r_d0 = client.get(f"/api/v1/assets/{tone_id}").json()["downloads"]
        rt = client.get(f"/api/v1/assets/{tone_id}/thumbnail")
        assert rt.status_code == 200 and rt.content.startswith(b"\x89PNG")
        rd = client.get(f"/api/v1/assets/{tone_id}/download")
        assert rd.status_code == 200 and "x-crowpack-sha256" in {k.lower(): v for k, v in rd.headers.items()}
        ok, _, _, err = verify_crowpack_bytes(rd.content)
        assert ok, err
        r_d1 = client.get(f"/api/v1/assets/{tone_id}").json()["downloads"]
        assert r_d1 == r_d0 + 1, (r_d0, r_d1)

        # 5. Auth register / login / me
        r = client.post("/api/v1/auth/register", json={"username": "artist_one", "displayName": "Artist One", "password": "password123"})
        assert r.status_code == 200, r.text
        tok = r.json()["token"]
        hdrs = {"Authorization": f"Bearer {tok}"}
        r_me = client.get("/api/v1/auth/me", headers=hdrs)
        assert r_me.status_code == 200 and r_me.json()["username"] == "artist_one"

        # 6. Upload valid signed .crowpack
        valid_bytes, valid_man = build_signed_crowpack_bytes(
            {
                "packId": "artist-test-pack",
                "name": "Artist Test Pack",
                "author": "Artist One",
                "version": "1.0.0",
                "description": "Signed test bundle",
            },
            {"tones/demo.json": b'{"density": 0.35}'},
        )
        r_up = client.post(
            "/api/v1/assets",
            headers=hdrs,
            files={"file": ("artist-test-pack.crowpack", valid_bytes, "application/octet-stream")},
            data={"category": "tone", "license": "CC0", "tags": "test,demo"},
        )
        assert r_up.status_code == 201, r_up.text
        assert r_up.json()["manifestDigestSha256"] == valid_man["manifestDigestSha256"]

        # 7. Reject tampered .crowpack
        tampered = bytearray(valid_bytes)
        tampered[len(tampered) // 2] ^= 0xFF
        r_bad = client.post(
            "/api/v1/assets",
            headers=hdrs,
            files={"file": ("tampered.crowpack", bytes(tampered), "application/octet-stream")},
            data={"category": "tone"},
        )
        assert r_bad.status_code == 400, r_bad.text

        # 8. Reject path traversal entry inside ZIP
        ev_buf = io.BytesIO()
        with zipfile.ZipFile(ev_buf, "w") as zf:
            zf.writestr("../evil.txt", b"boom")
            zf.writestr("manifest.json", b"{}")
        r_trav = client.post(
            "/api/v1/assets",
            headers=hdrs,
            files={"file": ("evil.crowpack", ev_buf.getvalue(), "application/octet-stream")},
            data={"category": "prop"},
        )
        assert r_trav.status_code == 400, r_trav.text

        # 9. Review & average rating recalculation + moderation report
        r_rev = client.post("/api/v1/assets/artist-test-pack/reviews", headers=hdrs, json={"rating": 4, "comment": "Great!"})
        assert r_rev.status_code == 200 and r_rev.json()["ratingCount"] == 1 and r_rev.json()["avgRating"] == 4.0
        r_rep = client.post("/api/v1/assets/artist-test-pack/report", headers=hdrs, json={"reason": "Test report"})
        assert r_rep.status_code == 200 and r_rep.json()["ok"] is True

        # 10. Non-owner cannot delete; owner can delete
        r2 = client.post("/api/v1/auth/register", json={"username": "other_user", "password": "password123"})
        hdrs2 = {"Authorization": f"Bearer {r2.json()['token']}"}
        assert client.delete("/api/v1/assets/artist-test-pack", headers=hdrs2).status_code == 403
        assert client.delete("/api/v1/assets/artist-test-pack", headers=hdrs).status_code == 200

    print("store/test_store.py: ALL 10 CHECKS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
