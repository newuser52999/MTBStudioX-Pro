# ForMesh3D API contract — reviewed 2026-12-12

Source: https://github.com/Silentzx2/ForMesh3D/blob/main/Docs/api-documentation.md

Default endpoint: http://localhost:7842 ; disabled by default.
GET /openapi.json before enabling requests; validate exact schema.
GET /api/v1/system/health
GET /api/v1/system/models
POST /api/v1/file-upload/image
POST /api/v1/generate
POST /api/v1/texture
POST /api/v1/rig
POST /api/v1/retopo
POST /api/v1/unwrap
POST /api/v1/motion
GET /api/v1/system/jobs/{job_id}
POST /api/v1/system/jobs/{job_id}/cancel
GET /api/v1/system/jobs/{job_id}/download

Character and Stage Generator should use the same optional provider adapter. Download into staging, validate format and size, preview, then register via AssetDatabase with provenance and explicit approval. No overwrite. No automatic remote connection. Native tools remain available if provider is offline. No exact request payload assumed without live schema. Status: documented contract only; live service and native build not available for verification.
