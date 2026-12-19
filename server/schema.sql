-- Not Meow groups: who is in which group, their focus minutes per week, and the
-- weekly bets. No tasks, no apps, no e-mail: a name you choose, your cat, and numbers.
CREATE TABLE IF NOT EXISTS members (
  id TEXT PRIMARY KEY,           -- random, made by the server
  secret_hash TEXT NOT NULL,     -- SHA-256 of the secret the app keeps
  name TEXT NOT NULL,
  cat TEXT NOT NULL DEFAULT 'misifus',
  acc INTEGER NOT NULL DEFAULT -1,
  streak INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS groups (
  code TEXT PRIMARY KEY,         -- six letters, to share
  name TEXT NOT NULL,
  owner TEXT NOT NULL,
  created INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS membership (
  code TEXT NOT NULL,
  member TEXT NOT NULL,
  joined INTEGER NOT NULL,
  PRIMARY KEY (code, member)
);
CREATE TABLE IF NOT EXISTS hours (
  member TEXT NOT NULL,
  week TEXT NOT NULL,            -- ISO week, like 2027-W02
  minutes INTEGER NOT NULL,
  PRIMARY KEY (member, week)
);
CREATE TABLE IF NOT EXISTS bets (
  code TEXT NOT NULL,
  member TEXT NOT NULL,
  week TEXT NOT NULL,
  goal INTEGER NOT NULL,         -- minutes of focus the member promised
  bet INTEGER NOT NULL,          -- croquetas put in
  claimed INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (code, member, week)
);
