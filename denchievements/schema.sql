CREATE TABLE IF NOT EXISTS users (
  id TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  key_hash TEXT,
  created INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS unlocks (
  user_id TEXT NOT NULL,
  game TEXT NOT NULL,
  ach_id TEXT NOT NULL,
  ts INTEGER NOT NULL,
  PRIMARY KEY (user_id, game, ach_id)
);
