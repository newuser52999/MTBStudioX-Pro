-- SQLite reference schema; migration into existing storage requires review.
PRAGMA foreign_keys=ON;
BEGIN;
CREATE TABLE IF NOT EXISTS knowledge_content(
 sha256 TEXT PRIMARY KEY CHECK(length(sha256)=64 AND sha256 NOT GLOB '*[^0-9a-f]*'),
 body BLOB NOT NULL CHECK(length(body)<=16777216)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS knowledge_record(
 id INTEGER PRIMARY KEY,
 content_hash TEXT REFERENCES knowledge_content(sha256) ON DELETE RESTRICT,
 title TEXT NOT NULL CHECK(length(title) BETWEEN 1 AND 512),
 kind TEXT NOT NULL CHECK(kind IN ('formula','code','conversation','benchmark','lesson','research')),
 status TEXT NOT NULL CHECK(status IN ('unverified','validated','failed','superseded')),
 source TEXT NOT NULL CHECK(length(source) BETWEEN 1 AND 4096),
 license TEXT NOT NULL,
 lesson TEXT NOT NULL DEFAULT '',
 evidence TEXT NOT NULL DEFAULT '',
 supersedes INTEGER REFERENCES knowledge_record(id) ON DELETE RESTRICT,
 CHECK(supersedes IS NULL OR supersedes<>id),
 CHECK(status NOT IN ('failed','superseded') OR length(lesson)>0),
 CHECK(status<>'validated' OR length(evidence)>0),
 CHECK(content_hash IS NOT NULL OR (status IN ('failed','superseded') AND length(lesson)>0))
);
CREATE INDEX IF NOT EXISTS knowledge_status_idx ON knowledge_record(status,kind);
CREATE INDEX IF NOT EXISTS knowledge_hash_idx ON knowledge_record(content_hash);
COMMIT;
-- Application verifies SHA-256 against bytes, consent and provenance before insertion.
-- Remove obsolete payload only after preserving lesson/evidence and clearing all references transactionally.
-- No automatic model training or external disclosure.
