-- Which machine is Our servers (worker/world.mjs). One row per world, today there is one, "main". epoch goes up by one each time
-- another machine takes over, good_until (ms) is renewed by the machine in charge. No addresses here, those are a Worker secret.
CREATE TABLE IF NOT EXISTS worlds(
 world TEXT PRIMARY KEY,
 machine TEXT NOT NULL,
 epoch INTEGER NOT NULL,
 good_until INTEGER NOT NULL
);
-- Starts of Our servers per day and country, totals only (worker/world.mjs). Rows go after 30 days.
CREATE TABLE IF NOT EXISTS starts_by_country(
 day TEXT NOT NULL,
 country TEXT NOT NULL,
 starts INTEGER NOT NULL,
 PRIMARY KEY(day,country)
);
