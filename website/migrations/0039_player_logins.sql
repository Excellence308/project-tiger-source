-- Project Tiger accounts (worker/player-accounts.mjs): a name and a password, for the tester id whose Guardian it keeps. Salted and peppered
-- hashes only. They replace the sign-in with Discord: nothing reads tester_links and web_sessions any more, and nothing of them is deleted.
CREATE TABLE IF NOT EXISTS player_logins(
 name_lc TEXT PRIMARY KEY,
 name TEXT NOT NULL,
 tester TEXT NOT NULL UNIQUE,
 salt TEXT NOT NULL,
 password_hash TEXT NOT NULL,
 recovery_hash TEXT NOT NULL,
 created_at TEXT NOT NULL
);
-- Signed-in browsers: the SHA-256 of the cookie's token, for 24 hours.
CREATE TABLE IF NOT EXISTS player_sessions(
 token_sha256 TEXT PRIMARY KEY,
 login TEXT NOT NULL,
 expires_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS player_sessions_login ON player_sessions(login);
-- Set together with revoked_at when the player signed out. Without it, staff switched the key off.
ALTER TABLE tester_keys ADD COLUMN signed_out_at TEXT;
