-- MedMate SQLite Database Schema
-- Full Title: MedMate - Medication Expiry and Missed Dose Prevention System

PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS users (
    user_id       INTEGER PRIMARY KEY AUTOINCREMENT,
    full_name     TEXT NOT NULL CHECK (length(trim(full_name)) >= 2),
    email         TEXT NOT NULL UNIQUE COLLATE NOCASE,
    password_hash TEXT NOT NULL,
    password_salt TEXT NOT NULL,
    created_at    TEXT NOT NULL                -- Format: YYYY-MM-DD HH:MM:SS
);

CREATE TABLE IF NOT EXISTS sessions (
    token_hash TEXT PRIMARY KEY,               -- SHA-256 hex digest of random session token
    user_id    INTEGER NOT NULL,
    created_at INTEGER NOT NULL,               -- Unix epoch seconds
    expires_at INTEGER NOT NULL,               -- Unix epoch seconds
    FOREIGN KEY (user_id) REFERENCES users(user_id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS medicines (
    medicine_id        INTEGER PRIMARY KEY,
    user_id            INTEGER NOT NULL DEFAULT 0, -- 0 = legacy pre-auth records (never exposed to users)
    medicine_name      TEXT NOT NULL CHECK (length(trim(medicine_name)) > 0),
    quantity           INTEGER NOT NULL CHECK (quantity >= 0),
    expiry_date        TEXT NOT NULL,              -- Format: YYYY-MM-DD
    dosage_description TEXT DEFAULT '',
    notes              TEXT DEFAULT ''
);

CREATE TABLE IF NOT EXISTS dose_schedules (
    dose_id             INTEGER PRIMARY KEY,
    user_id             INTEGER NOT NULL DEFAULT 0,
    medicine_id         INTEGER NOT NULL,
    scheduled_date_time TEXT NOT NULL,             -- Format: YYYY-MM-DD HH:MM
    status              TEXT NOT NULL DEFAULT 'Pending'
                        CHECK (status IN ('Pending', 'Taken', 'Missed')),
    FOREIGN KEY (medicine_id) REFERENCES medicines(medicine_id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS dose_history (
    history_id          INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id             INTEGER NOT NULL DEFAULT 0,
    dose_id             INTEGER NOT NULL,
    medicine_id         INTEGER NOT NULL,
    scheduled_date_time TEXT NOT NULL,             -- Format: YYYY-MM-DD HH:MM
    recorded_date_time  TEXT NOT NULL,             -- Format: YYYY-MM-DD HH:MM
    status              TEXT NOT NULL CHECK (status IN ('Taken', 'Missed')),
    note                TEXT DEFAULT '',
    FOREIGN KEY (medicine_id) REFERENCES medicines(medicine_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_sessions_user ON sessions(user_id);
CREATE INDEX IF NOT EXISTS idx_sessions_expires ON sessions(expires_at);
CREATE INDEX IF NOT EXISTS idx_medicines_user ON medicines(user_id);
CREATE INDEX IF NOT EXISTS idx_medicines_expiry ON medicines(expiry_date);
CREATE INDEX IF NOT EXISTS idx_doses_user ON dose_schedules(user_id);
CREATE INDEX IF NOT EXISTS idx_doses_scheduled ON dose_schedules(scheduled_date_time);
CREATE INDEX IF NOT EXISTS idx_history_user ON dose_history(user_id);
CREATE INDEX IF NOT EXISTS idx_history_dose ON dose_history(dose_id);
