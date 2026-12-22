CREATE TABLE IF NOT EXISTS codes (
  code TEXT PRIMARY KEY,
  email TEXT NOT NULL,
  created_at TEXT NOT NULL,
  activations INTEGER NOT NULL DEFAULT 0,
  last_activated_at TEXT,
  revoked INTEGER NOT NULL DEFAULT 0
);
