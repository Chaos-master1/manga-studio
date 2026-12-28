"""Crow Asset Store Backend — FastAPI + SQLite WAL + Signed .crowpack Registry.

Launch locally:
    python store/server.py

Environment variables:
    CROW_STORE_HOST      (default: 127.0.0.1)
    CROW_STORE_PORT      (default: 8787)
    CROW_STORE_DATA_DIR  (default: ./store/data)
    CROW_STORE_SECRET    (default: random ephemeral or stored secret file)
"""

from __future__ import annotations

import base64
import hashlib
import hmac
import json
import os
import secrets
import sqlite3
import time
from contextlib import asynccontextmanager
from pathlib import Path
from typing import Optional

from fastapi import Depends, FastAPI, File, Form, Header, HTTPException, Query, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, HTMLResponse, Response
from pydantic import BaseModel, Field

from seed_packs import SAFE_PACK_ID_RE, generate_seed_packs, render_thumbnail_png, verify_crowpack_bytes

BASE_DIR = Path(__file__).resolve().parent
DATA_DIR = Path(os.environ.get("CROW_STORE_DATA_DIR", str(BASE_DIR / "data")))
PACKS_DIR = DATA_DIR / "packs"
THUMBS_DIR = DATA_DIR / "thumbs"
DB_PATH = DATA_DIR / "store.db"
SECRET_PATH = DATA_DIR / ".jwt_secret"
WEB_INDEX_PATH = BASE_DIR / "web" / "index.html"
MAX_UPLOAD_BYTES = 250 * 1024 * 1024


def _load_secret() -> bytes:
    env_sec = os.environ.get("CROW_STORE_SECRET", "").strip()
    if env_sec:
        return env_sec.encode("utf-8")
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    if SECRET_PATH.exists():
        raw = SECRET_PATH.read_text(encoding="utf-8").strip()
        if len(raw) >= 32:
            return raw.encode("utf-8")
    gen = secrets.token_hex(32)
    SECRET_PATH.write_text(gen, encoding="utf-8")
    return gen.encode("utf-8")


TOKEN_SECRET = _load_secret()


def _b64u_encode(b: bytes) -> str:
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode("ascii")


def _b64u_decode(s: str) -> bytes:
    pad = "=" * ((4 - len(s) % 4) % 4)
    return base64.urlsafe_b64decode(s + pad)


def create_token(user_id: int, username: str, display_name: str, ttl_sec: int = 86400 * 14) -> str:
    payload = {
        "sub": user_id,
        "u": username,
        "dn": display_name,
        "exp": int(time.time()) + ttl_sec,
    }
    p_b64 = _b64u_encode(json.dumps(payload, separators=(",", ":")).encode("utf-8"))
    sig = hmac.new(TOKEN_SECRET, p_b64.encode("ascii"), hashlib.sha256).digest()
    return f"{p_b64}.{_b64u_encode(sig)}"


def decode_token(token: str) -> dict:
    parts = token.split(".")
    if len(parts) != 2:
        raise HTTPException(status_code=401, detail="Malformed auth token.")
    p_b64, s_b64 = parts
    expected = _b64u_encode(hmac.new(TOKEN_SECRET, p_b64.encode("ascii"), hashlib.sha256).digest())
    if not hmac.compare_digest(s_b64, expected):
        raise HTTPException(status_code=401, detail="Invalid auth token signature.")
    try:
        payload = json.loads(_b64u_decode(p_b64).decode("utf-8"))
    except Exception:
        raise HTTPException(status_code=401, detail="Invalid token payload.")
    if int(payload.get("exp", 0)) < int(time.time()):
        raise HTTPException(status_code=401, detail="Auth token expired.")
    return payload


def hash_password(password: str, salt: Optional[str] = None) -> str:
    s = salt or secrets.token_hex(16)
    dk = hashlib.pbkdf2_hmac("sha256", password.encode("utf-8"), s.encode("ascii"), 120_000)
    return f"{s}${dk.hex()}"


def verify_password(password: str, stored: str) -> bool:
    if "$" not in stored:
        return False
    salt, digest_hex = stored.split("$", 1)
    return hmac.compare_digest(hash_password(password, salt), f"{salt}${digest_hex}")


def get_db() -> sqlite3.Connection:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(str(DB_PATH), check_same_thread=False)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA journal_mode=WAL;")
    conn.execute("PRAGMA foreign_keys=ON;")
    return conn


def init_db_and_seed() -> None:
    PACKS_DIR.mkdir(parents=True, exist_ok=True)
    THUMBS_DIR.mkdir(parents=True, exist_ok=True)
    conn = get_db()
    with conn:
        conn.executescript(
            """
            CREATE TABLE IF NOT EXISTS users (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                username TEXT UNIQUE NOT NULL,
                display_name TEXT NOT NULL,
                password_hash TEXT NOT NULL,
                created_at INTEGER NOT NULL
            );
            CREATE TABLE IF NOT EXISTS assets (
                pack_id TEXT PRIMARY KEY,
                name TEXT NOT NULL,
                author TEXT NOT NULL,
                owner_user_id INTEGER,
                version TEXT NOT NULL,
                category TEXT NOT NULL,
                license TEXT NOT NULL,
                ai_provenance_tag TEXT NOT NULL,
                description TEXT NOT NULL,
                tags TEXT NOT NULL,
                byte_size INTEGER NOT NULL,
                manifest_digest_sha256 TEXT NOT NULL,
                manifest_json TEXT NOT NULL,
                downloads INTEGER NOT NULL DEFAULT 0,
                avg_rating REAL NOT NULL DEFAULT 0.0,
                rating_count INTEGER NOT NULL DEFAULT 0,
                created_at INTEGER NOT NULL,
                FOREIGN KEY(owner_user_id) REFERENCES users(id)
            );
            CREATE TABLE IF NOT EXISTS reviews (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                pack_id TEXT NOT NULL,
                user_id INTEGER NOT NULL,
                username TEXT NOT NULL,
                rating INTEGER NOT NULL,
                comment TEXT NOT NULL,
                created_at INTEGER NOT NULL,
                UNIQUE(pack_id, user_id),
                FOREIGN KEY(pack_id) REFERENCES assets(pack_id) ON DELETE CASCADE
            );
            CREATE TABLE IF NOT EXISTS reports (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                pack_id TEXT NOT NULL,
                reporter_user_id INTEGER,
                reason TEXT NOT NULL,
                created_at INTEGER NOT NULL,
                FOREIGN KEY(pack_id) REFERENCES assets(pack_id) ON DELETE CASCADE
            );
            """
        )
        cur = conn.execute("SELECT COUNT(*) AS c FROM assets").fetchone()
        if cur["c"] == 0:
            now = int(time.time())
            packs = generate_seed_packs(DATA_DIR / "_seed_tmp")
            for idx, (manifest, pack_bytes, thumb_bytes) in enumerate(packs):
                pid = manifest["packId"]
                (PACKS_DIR / f"{pid}.crowpack").write_bytes(pack_bytes)
                (THUMBS_DIR / f"{pid}.png").write_bytes(thumb_bytes)
                seed_downloads = 420 - idx * 38
                conn.execute(
                    """
                    INSERT OR IGNORE INTO assets (
                        pack_id, name, author, owner_user_id, version, category,
                        license, ai_provenance_tag, description, tags,
                        byte_size, manifest_digest_sha256, manifest_json,
                        downloads, avg_rating, rating_count, created_at
                    ) VALUES (?, ?, ?, NULL, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                    """,
                    (
                        pid,
                        manifest["name"],
                        manifest["author"],
                        manifest["version"],
                        manifest["category"],
                        manifest["license"],
                        manifest["aiProvenanceTag"],
                        manifest["description"],
                        manifest["tags"],
                        len(pack_bytes),
                        manifest["manifestDigestSha256"],
                        json.dumps(manifest),
                        max(12, seed_downloads),
                        4.8 - (idx % 3) * 0.1,
                        18 + (8 - idx) * 3,
                        now - idx * 3600,
                    ),
                )
    conn.close()


def current_user(authorization: Optional[str] = Header(default=None)) -> dict:
    if not authorization or not authorization.lower().startswith("bearer "):
        raise HTTPException(status_code=401, detail="Missing Bearer token.")
    token = authorization.split(" ", 1)[1].strip()
    return decode_token(token)


def row_to_asset_dict(row: sqlite3.Row, include_manifest: bool = False) -> dict:
    d = {
        "packId": row["pack_id"],
        "name": row["name"],
        "author": row["author"],
        "version": row["version"],
        "category": row["category"],
        "license": row["license"],
        "aiProvenanceTag": row["ai_provenance_tag"],
        "description": row["description"],
        "tags": [t for t in row["tags"].split(",") if t],
        "byteSize": row["byte_size"],
        "manifestDigestSha256": row["manifest_digest_sha256"],
        "downloads": row["downloads"],
        "avgRating": round(float(row["avg_rating"]), 2),
        "ratingCount": row["rating_count"],
        "createdAt": row["created_at"],
        "thumbnailUrl": f"/api/v1/assets/{row['pack_id']}/thumbnail",
        "downloadUrl": f"/api/v1/assets/{row['pack_id']}/download",
    }
    if include_manifest:
        try:
            d["manifest"] = json.loads(row["manifest_json"])
        except Exception:
            d["manifest"] = {}
    return d


@asynccontextmanager
async def lifespan(_app: FastAPI):
    init_db_and_seed()
    yield


app = FastAPI(title="Crow Asset Store API", version="1.0.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)


class RegisterReq(BaseModel):
    username: str = Field(min_length=3, max_length=32, pattern=r"^[a-zA-Z0-9_-]+$")
    displayName: str = Field(default="", max_length=64)
    password: str = Field(min_length=6, max_length=128)


class LoginReq(BaseModel):
    username: str
    password: str


class ReviewReq(BaseModel):
    rating: int = Field(ge=1, le=5)
    comment: str = Field(default="", max_length=1000)


class ReportReq(BaseModel):
    reason: str = Field(min_length=3, max_length=500)


@app.get("/", response_class=HTMLResponse)
def serve_storefront():
    if not WEB_INDEX_PATH.exists():
        return HTMLResponse("<h1>Crow Asset Store</h1><p>Missing store/web/index.html</p>", status_code=200)
    return HTMLResponse(WEB_INDEX_PATH.read_text(encoding="utf-8"))


@app.get("/api/v1/health")
def health():
    conn = get_db()
    cnt = conn.execute("SELECT COUNT(*) AS c FROM assets").fetchone()["c"]
    conn.close()
    return {"status": "ok", "service": "crow-asset-store", "schema": "crowpack/1", "assetCount": cnt}


@app.post("/api/v1/auth/register")
def register(req: RegisterReq):
    uname = req.username.strip().lower()
    dn = req.displayName.strip() or req.username.strip()
    conn = get_db()
    try:
        with conn:
            cur = conn.execute(
                "INSERT INTO users (username, display_name, password_hash, created_at) VALUES (?, ?, ?, ?)",
                (uname, dn, hash_password(req.password), int(time.time())),
            )
            uid = cur.lastrowid
    except sqlite3.IntegrityError:
        conn.close()
        raise HTTPException(status_code=409, detail="Username already exists.")
    conn.close()
    token = create_token(uid, uname, dn)
    return {"token": token, "user": {"id": uid, "username": uname, "displayName": dn}}


@app.post("/api/v1/auth/login")
def login(req: LoginReq):
    uname = req.username.strip().lower()
    conn = get_db()
    row = conn.execute("SELECT * FROM users WHERE username = ?", (uname,)).fetchone()
    conn.close()
    if not row or not verify_password(req.password, row["password_hash"]):
        raise HTTPException(status_code=401, detail="Invalid username or password.")
    token = create_token(row["id"], row["username"], row["display_name"])
    return {"token": token, "user": {"id": row["id"], "username": row["username"], "displayName": row["display_name"]}}


@app.get("/api/v1/auth/me")
def auth_me(user: dict = Depends(current_user)):
    return {"id": user["sub"], "username": user["u"], "displayName": user["dn"]}


@app.get("/api/v1/assets")
def list_assets(
    q: str = Query(default=""),
    category: str = Query(default=""),
    license: str = Query(default=""),
    provenance: str = Query(default=""),
    sort: str = Query(default="trending"),
    page: int = Query(default=1, ge=1),
    limit: int = Query(default=24, ge=1, le=100),
):
    where = []
    params = []
    if q.strip():
        like = f"%{q.strip()}%"
        where.append("(name LIKE ? OR description LIKE ? OR tags LIKE ? OR author LIKE ? OR pack_id LIKE ?)")
        params.extend([like, like, like, like, like])
    if category.strip() and category.strip().lower() != "all":
        where.append("LOWER(category) = LOWER(?)")
        params.append(category.strip())
    if license.strip() and license.strip().lower() != "all":
        where.append("LOWER(license) = LOWER(?)")
        params.append(license.strip())
    if provenance.strip() and provenance.strip().lower() != "all":
        where.append("LOWER(ai_provenance_tag) = LOWER(?)")
        params.append(provenance.strip())

    where_sql = f"WHERE {' AND '.join(where)}" if where else ""
    order_map = {
        "trending": "(downloads * 0.6 + avg_rating * rating_count * 12) DESC, created_at DESC",
        "newest": "created_at DESC",
        "downloads": "downloads DESC, created_at DESC",
        "rating": "avg_rating DESC, rating_count DESC",
    }
    order_sql = order_map.get(sort.strip().lower(), order_map["trending"])
    offset = (page - 1) * limit

    conn = get_db()
    total = conn.execute(f"SELECT COUNT(*) AS c FROM assets {where_sql}", params).fetchone()["c"]
    rows = conn.execute(
        f"SELECT * FROM assets {where_sql} ORDER BY {order_sql} LIMIT ? OFFSET ?",
        [*params, limit, offset],
    ).fetchall()
    conn.close()
    return {
        "items": [row_to_asset_dict(r) for r in rows],
        "total": total,
        "page": page,
        "limit": limit,
    }


@app.get("/api/v1/assets/{pack_id}")
def get_asset_detail(pack_id: str):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    conn = get_db()
    row = conn.execute("SELECT * FROM assets WHERE pack_id = ?", (pack_id,)).fetchone()
    if not row:
        conn.close()
        raise HTTPException(status_code=404, detail="Asset pack not found.")
    revs = conn.execute(
        "SELECT username, rating, comment, created_at FROM reviews WHERE pack_id = ? ORDER BY created_at DESC LIMIT 50",
        (pack_id,),
    ).fetchall()
    conn.close()
    out = row_to_asset_dict(row, include_manifest=True)
    out["reviews"] = [
        {"username": rv["username"], "rating": rv["rating"], "comment": rv["comment"], "createdAt": rv["created_at"]}
        for rv in revs
    ]
    return out


@app.get("/api/v1/assets/{pack_id}/thumbnail")
def get_asset_thumbnail(pack_id: str):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    thumb_path = THUMBS_DIR / f"{pack_id}.png"
    if not thumb_path.exists():
        raise HTTPException(status_code=404, detail="Thumbnail not found.")
    return FileResponse(str(thumb_path), media_type="image/png")


@app.get("/api/v1/assets/{pack_id}/download")
def download_asset(pack_id: str):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    conn = get_db()
    row = conn.execute("SELECT pack_id, manifest_digest_sha256 FROM assets WHERE pack_id = ?", (pack_id,)).fetchone()
    if not row:
        conn.close()
        raise HTTPException(status_code=404, detail="Asset pack not found.")
    pack_path = PACKS_DIR / f"{pack_id}.crowpack"
    if not pack_path.exists():
        conn.close()
        raise HTTPException(status_code=404, detail="Pack file missing on disk.")
    with conn:
        conn.execute("UPDATE assets SET downloads = downloads + 1 WHERE pack_id = ?", (pack_id,))
    conn.close()
    return FileResponse(
        str(pack_path),
        media_type="application/octet-stream",
        filename=f"{pack_id}.crowpack",
        headers={"X-CrowPack-SHA256": row["manifest_digest_sha256"]},
    )


@app.post("/api/v1/assets", status_code=201)
async def upload_asset(
    file: UploadFile = File(...),
    category: str = Form(default="asset"),
    license: str = Form(default="CC-BY-4.0"),
    tags: str = Form(default=""),
    user: dict = Depends(current_user),
):
    data = await file.read()
    if len(data) > MAX_UPLOAD_BYTES:
        raise HTTPException(status_code=413, detail="Upload exceeds 250 MB limit.")

    ok, manifest, preview_bytes, err = verify_crowpack_bytes(data)
    if not ok or manifest is None:
        raise HTTPException(status_code=400, detail=err)

    pid = manifest["packId"]
    conn = get_db()
    existing = conn.execute("SELECT owner_user_id FROM assets WHERE pack_id = ?", (pid,)).fetchone()
    if existing and existing["owner_user_id"] != user["sub"]:
        conn.close()
        raise HTTPException(status_code=409, detail="packId already owned by another creator.")

    if not preview_bytes:
        preview_bytes = render_thumbnail_png(manifest["name"], manifest.get("description", ""), category, (220, 61, 52))

    (PACKS_DIR / f"{pid}.crowpack").write_bytes(data)
    (THUMBS_DIR / f"{pid}.png").write_bytes(preview_bytes)

    clean_tags = ",".join([t.strip().lower() for t in tags.split(",") if t.strip()])
    now = int(time.time())
    author_name = manifest.get("author") or user["dn"]
    with conn:
        if existing:
            conn.execute(
                """
                UPDATE assets SET name=?, author=?, version=?, category=?, license=?,
                    ai_provenance_tag=?, description=?, tags=?, byte_size=?,
                    manifest_digest_sha256=?, manifest_json=?
                WHERE pack_id=?
                """,
                (
                    manifest["name"],
                    author_name,
                    manifest.get("version", "1.0.0"),
                    category.strip() or "asset",
                    license.strip() or "CC-BY-4.0",
                    manifest.get("aiProvenanceTag", "clean-room"),
                    manifest.get("description", ""),
                    clean_tags,
                    len(data),
                    manifest["manifestDigestSha256"],
                    json.dumps(manifest),
                    pid,
                ),
            )
        else:
            conn.execute(
                """
                INSERT INTO assets (
                    pack_id, name, author, owner_user_id, version, category,
                    license, ai_provenance_tag, description, tags,
                    byte_size, manifest_digest_sha256, manifest_json,
                    downloads, avg_rating, rating_count, created_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, 0.0, 0, ?)
                """,
                (
                    pid,
                    manifest["name"],
                    author_name,
                    user["sub"],
                    manifest.get("version", "1.0.0"),
                    category.strip() or "asset",
                    license.strip() or "CC-BY-4.0",
                    manifest.get("aiProvenanceTag", "clean-room"),
                    manifest.get("description", ""),
                    clean_tags,
                    len(data),
                    manifest["manifestDigestSha256"],
                    json.dumps(manifest),
                    now,
                ),
            )
    row = conn.execute("SELECT * FROM assets WHERE pack_id = ?", (pid,)).fetchone()
    conn.close()
    return row_to_asset_dict(row, include_manifest=True)


@app.delete("/api/v1/assets/{pack_id}")
def delete_asset(pack_id: str, user: dict = Depends(current_user)):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    conn = get_db()
    row = conn.execute("SELECT owner_user_id FROM assets WHERE pack_id = ?", (pack_id,)).fetchone()
    if not row:
        conn.close()
        raise HTTPException(status_code=404, detail="Asset pack not found.")
    if row["owner_user_id"] != user["sub"]:
        conn.close()
        raise HTTPException(status_code=403, detail="Only the creator can delete this pack.")
    with conn:
        conn.execute("DELETE FROM assets WHERE pack_id = ?", (pack_id,))
    conn.close()
    (PACKS_DIR / f"{pack_id}.crowpack").unlink(missing_ok=True)
    (THUMBS_DIR / f"{pack_id}.png").unlink(missing_ok=True)
    return {"deleted": True, "packId": pack_id}


@app.post("/api/v1/assets/{pack_id}/reviews")
def post_review(pack_id: str, req: ReviewReq, user: dict = Depends(current_user)):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    conn = get_db()
    row = conn.execute("SELECT pack_id FROM assets WHERE pack_id = ?", (pack_id,)).fetchone()
    if not row:
        conn.close()
        raise HTTPException(status_code=404, detail="Asset pack not found.")
    with conn:
        conn.execute(
            """
            INSERT INTO reviews (pack_id, user_id, username, rating, comment, created_at)
            VALUES (?, ?, ?, ?, ?, ?)
            ON CONFLICT(pack_id, user_id) DO UPDATE SET
                rating=excluded.rating, comment=excluded.comment, created_at=excluded.created_at
            """,
            (pack_id, user["sub"], user["dn"], req.rating, req.comment.strip(), int(time.time())),
        )
        stats = conn.execute(
            "SELECT AVG(rating) AS avg_r, COUNT(*) AS cnt FROM reviews WHERE pack_id = ?",
            (pack_id,),
        ).fetchone()
        conn.execute(
            "UPDATE assets SET avg_rating=?, rating_count=? WHERE pack_id=?",
            (float(stats["avg_r"] or 0.0), int(stats["cnt"]), pack_id),
        )
    conn.close()
    return {"ok": True, "avgRating": round(float(stats["avg_r"] or 0.0), 2), "ratingCount": int(stats["cnt"])}


@app.post("/api/v1/assets/{pack_id}/report")
def report_asset(pack_id: str, req: ReportReq, user: dict = Depends(current_user)):
    if not SAFE_PACK_ID_RE.match(pack_id):
        raise HTTPException(status_code=400, detail="Invalid packId.")
    conn = get_db()
    row = conn.execute("SELECT pack_id FROM assets WHERE pack_id = ?", (pack_id,)).fetchone()
    if not row:
        conn.close()
        raise HTTPException(status_code=404, detail="Asset pack not found.")
    with conn:
        conn.execute(
            "INSERT INTO reports (pack_id, reporter_user_id, reason, created_at) VALUES (?, ?, ?, ?)",
            (pack_id, user["sub"], req.reason.strip(), int(time.time())),
        )
    conn.close()
    return {"ok": True, "message": "Report submitted for moderation review."}


if __name__ == "__main__":
    import uvicorn

    host = os.environ.get("CROW_STORE_HOST", "127.0.0.1")
    port = int(os.environ.get("CROW_STORE_PORT", "8787"))
    uvicorn.run(app, host=host, port=port)
