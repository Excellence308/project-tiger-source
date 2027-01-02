-- Nobody asks for a key any more: the launcher gets its own at the first Play (worker/tester-keys.mjs, POST /api/tester/new).
-- Such a row's discord_user is "quiet:<tester>" until its player signs in with Discord.
-- seen_from: a keyed hash of the address the identity was made or last used from, so that a banned player does not simply make another.
ALTER TABLE tester_keys ADD COLUMN seen_from TEXT;
-- The quiet identity of the launcher that asked for a Discord sign-in.
ALTER TABLE tester_links ADD COLUMN tester TEXT;
