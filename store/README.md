# Crow Asset Store (`store/`)

Self-hostable, Fab / Unity-style marketplace backend and dark web storefront for **Crow Studio** signed `.crowpack` bundles.

## Quick Start (Local)

```powershell
pip install -r store\requirements.txt
python store\server.py
```

Open **http://127.0.0.1:8787** in a browser, or connect directly inside Crow Studio via **`Materials -> Crow Asset Store...` (`Ctrl+Alt+S`)**.

On first launch, `store/server.py` initializes SQLite WAL (`store/data/store.db`) and seeds **8 signed `.crowpack` starter bundles** verified byte-for-byte against C++ `CrowPackManager`.

## Docker Deploy

```bash
docker build -t crow-asset-store ./store
docker run -d -p 8787:8787 -v crow_store_data:/data -e CROW_STORE_SECRET="replace-with-long-random-secret" crow-asset-store
```

## API Overview

| Method | Path | Purpose |
|---|---|---|
| `GET` | `/api/v1/health` | Service status & pack count |
| `POST` | `/api/v1/auth/register` / `/login` | Creator account & HMAC Bearer token |
| `GET` | `/api/v1/assets` | Filterable catalog (`q`, `category`, `license`, `provenance`, `sort`) |
| `GET` | `/api/v1/assets/{pack_id}` | Full manifest, reviews & SHA-256 digest |
| `GET` | `/api/v1/assets/{pack_id}/thumbnail` | PNG card preview |
| `GET` | `/api/v1/assets/{pack_id}/download` | Streams `.crowpack` + `X-CrowPack-SHA256` & increments download counter |
| `POST` | `/api/v1/assets` | Upload & server-verify signed `.crowpack` (Bearer auth) |
| `DELETE` | `/api/v1/assets/{pack_id}` | Delete own pack (Bearer auth) |
| `POST` | `/api/v1/assets/{pack_id}/reviews` | Submit 1–5★ review & recompute rating |
| `POST` | `/api/v1/assets/{pack_id}/report` | §40 moderation report |

## Tests

```powershell
python store\test_store.py
```
