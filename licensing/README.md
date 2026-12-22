# HITMAKER Complete Bundle — licensing foundation

**Status: development foundation only; not production ready.** No plugin is activated or protected by this commit. No storefront product has been modified or published.

## Existing repository
The current main branch builds the JUCE HITMAKR Tone Vault / Pedalboard standalone, VST3, and (on macOS) AU. Its CMake configuration disables JUCE CURL and embedded browser support. There is no pre-existing licensing layer.

## Scope
One Gumroad **HITMAKER Complete Bundle** product ID grants the entitlement `hitmaker.complete.v1` to every plugin explicitly included in the suite. One license may have two active device IDs. Server-issued offline leases expire after 30 days. Purchases are validated on the server, not in the plugin. Lifetime purchases can renew leases while valid; an offline lease is not a perpetual irrevocable grant.

## Server
`server/app.py` is a minimal FastAPI service exposing `POST /v1/activate`, `POST /v1/deactivate` and `GET /health`. It checks Gumroad's license verification endpoint with `increment_uses_count=false`, enforces a two-device limit using SQLite, and returns a signed Ed25519 JSON lease. It stores SHA-256 hashes of license keys, not plaintext keys. No private keys or Gumroad credentials belong in plugin binaries or source control.

Required environment:
- `GUMROAD_BUNDLE_PRODUCT_ID`: the Gumroad product ID for a **license-enabled** Complete Bundle product (not an individual plugin).
- `HITMAKER_ED25519_PRIVATE_KEY_PEM`: private signing key, stored only in the server secret manager. Supports escaped newline characters.
- `HITMAKER_LICENSE_DB`: optional SQLite path on persistent private storage.

Run locally: `pip install -r licensing/server/requirements.txt` then `uvicorn app:app --app-dir licensing/server --host 127.0.0.1 --port 8000`.

## Client contract (not yet integrated)
1. On first launch, show a license key field and create a privacy-preserving random installation ID; hash it to 64 lowercase hexadecimal characters for the `device_id` field. Do not fingerprint hardware without consent.
2. Send the key and device ID over HTTPS to your licensing server; **never** send them to an untrusted endpoint.
3. Verify the returned lease's Ed25519 signature over canonical JSON (sorted keys, compact separators, UTF-8), using an embedded **public** key. Check bundle ID, device ID, version, and expiry.
4. Store the signed lease using platform-protected storage. Every HITMAKER plugin reads the same lease, but never reads a private signing key.
5. Renew before expiry. On offline launch, accept only a valid unexpired signed lease. Never call the network or filesystem from the realtime audio callback.
6. Deactivation requires the license key and device ID; delete local lease after successful server response.

## Production blockers / security checklist
- Confirm Gumroad supports license keys for the selected bundle product; the existing `HITMAKR Plugin Suite 1.0` listing is currently an **unpublished ordinary product**, not a Gumroad bundle. Do not assume it issues license keys.
- Review the current Gumroad license API response shape and test valid, refunded, disputed, and chargeback purchases. Fail closed on unknown states. Do not assume Gumroad's own uses count is your device count.
- Add request rate limits, TLS termination, audit logs **without secrets**, abuse controls, database backup, deployment monitoring, and concurrency tests; replace the process-local lock with appropriate DB transactions for multi-worker deployments.
- Implement signed lease verification in the shared JUCE client, public-key rotation, rollback-resistant expiry checks, local secure storage, and cross-platform installation-ID sharing.
- Add a server-side product allowlist and explicit suite entitlement manifest, client tests, and an end-to-end test with a real Gumroad test purchase before enabling a paywall.
- Decide how refunds, revoked licenses, and lost device transfers are handled. Offline revocation takes effect at lease expiry unless a shorter lease is chosen.
- Never embed a Gumroad access token, signing private key, or customer license key in the repository, binary, or build logs.

## Example activation request
```json
{"license_key":"CUSTOMER-PROVIDED-KEY","device_id":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}
```
