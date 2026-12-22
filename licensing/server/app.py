"""HITMAKER bundle activation service. Never ship this server or its secrets inside plugins."""
import base64
import hashlib
import json
import os
import sqlite3
import threading
import time
from contextlib import contextmanager

import httpx
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

app = FastAPI(title="HITMAKER Bundle Licensing", docs_url=None, redoc_url=None)
_lock = threading.Lock()
DB = os.getenv("HITMAKER_LICENSE_DB", "licenses.sqlite3")
PRODUCT_ID = os.getenv("GUMROAD_BUNDLE_PRODUCT_ID", "")
PRIVATE_KEY_PEM = os.getenv("HITMAKER_ED25519_PRIVATE_KEY_PEM", "").replace("\\n", "\n")
BUNDLE_ID = "hitmaker.complete.v1"
MAX_DEVICES = 2
LEASE_SECONDS = 30 * 24 * 3600

class Activation(BaseModel):
    license_key: str = Field(min_length=6, max_length=256)
    device_id: str = Field(pattern=r"^[a-f0-9]{64}$")
    # Do not accept a client-supplied product ID or entitlement list.

class Deactivation(Activation):
    pass

@contextmanager
def db():
    conn = sqlite3.connect(DB, timeout=15, isolation_level=None)
    try:
        conn.execute("CREATE TABLE IF NOT EXISTS activations (license_hash TEXT NOT NULL, device_id TEXT NOT NULL, created INTEGER NOT NULL, PRIMARY KEY(license_hash,device_id))")
        yield conn
    finally:
        conn.close()

def license_hash(key: str) -> str:
    # Hash at rest; do not log the plaintext license key.
    return hashlib.sha256(key.encode("utf-8")).hexdigest()

async def validate_gumroad(key: str):
    if not PRODUCT_ID:
        raise HTTPException(503, "Bundle product is not configured")
    try:
        async with httpx.AsyncClient(timeout=10) as client:
            response = await client.post("https://api.gumroad.com/v2/licenses/verify", data={
                "product_id": PRODUCT_ID, "license_key": key, "increment_uses_count": "false"
            })
            response.raise_for_status()
            data = response.json()
    except (httpx.HTTPError, ValueError):
        raise HTTPException(503, "Purchase verification unavailable")
    purchase = data.get("purchase") or {}
    if not data.get("success") or not purchase or purchase.get("refunded") or purchase.get("chargebacked") or purchase.get("disputed"):
        raise HTTPException(403, "License is not valid")
    if purchase.get("product_id") and purchase["product_id"] != PRODUCT_ID:
        raise HTTPException(403, "Wrong product")
    return purchase

def sign_lease(key_hash: str, device_id: str):
    if not PRIVATE_KEY_PEM:
        raise HTTPException(503, "Signing key is not configured")
    try:
        private = serialization.load_pem_private_key(PRIVATE_KEY_PEM.encode(), password=None)
        if not isinstance(private, Ed25519PrivateKey):
            raise ValueError("Ed25519 signing key required")
    except (ValueError, TypeError):
        raise HTTPException(503, "Signing key configuration error")
    now = int(time.time())
    payload = {"v": 1, "bundle": BUNDLE_ID, "license_hash": key_hash, "device_id": device_id, "issued_at": now, "expires_at": now + LEASE_SECONDS}
    message = json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()
    return {"payload": payload, "signature": base64.urlsafe_b64encode(private.sign(message)).decode().rstrip("=")}

@app.post("/v1/activate")
async def activate(request: Activation):
    await validate_gumroad(request.license_key)
    key_hash = license_hash(request.license_key)
    with _lock, db() as conn:
        conn.execute("BEGIN IMMEDIATE")
        existing = conn.execute("SELECT 1 FROM activations WHERE license_hash=? AND device_id=?", (key_hash, request.device_id)).fetchone()
        count = conn.execute("SELECT COUNT(*) FROM activations WHERE license_hash=?", (key_hash,)).fetchone()[0]
        if not existing and count >= MAX_DEVICES:
            conn.execute("ROLLBACK")
            raise HTTPException(409, "Device limit reached")
        # Signing before committing avoids registering a device if configuration is incomplete.
        lease = sign_lease(key_hash, request.device_id)
        conn.execute("INSERT OR IGNORE INTO activations VALUES (?,?,?)", (key_hash, request.device_id, int(time.time())))
        conn.execute("COMMIT")
    return lease

@app.post("/v1/deactivate")
async def deactivate(request: Deactivation):
    await validate_gumroad(request.license_key)
    with _lock, db() as conn:
        conn.execute("DELETE FROM activations WHERE license_hash=? AND device_id=?", (license_hash(request.license_key), request.device_id))
    return {"deactivated": True}

@app.get("/health")
def health():
    return {"status": "ok"}
