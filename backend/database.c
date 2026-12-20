#include "database.h"
#include "medicine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *dbResultToString(DbResult result) {
    switch (result) {
        case DB_OK:
            return "Success";
        case DB_ERR_UNAVAILABLE:
            return "SQLite support unavailable (sqlite3.h / sqlite3.c not enabled at build time)";
        case DB_ERR_INVALID_ARG:
            return "Invalid database argument";
        case DB_ERR_OPEN:
            return "Failed to open SQLite database";
        case DB_ERR_SQL:
            return "SQLite query execution failed";
        case DB_ERR_NOT_FOUND:
            return "Record not found in database";
        case DB_ERR_CONFLICT:
            return "Duplicate or conflicting record in database";
        case DB_ERR_FOREIGN_KEY:
            return "Referenced record does not exist";
        case DB_ERR_ALLOC:
            return "Memory allocation failed";
        default:
            return "Unknown database error";
    }
}

const char *dbLastError(const MedMateDB *db) {
    if (db == NULL || db->last_error[0] == '\0') {
        return "";
    }
    return db->last_error;
}

#ifdef MEDMATE_USE_SQLITE

static const char *BASE_SCHEMA_SQL =
    "PRAGMA foreign_keys = ON;"
    "CREATE TABLE IF NOT EXISTS users ("
    "  user_id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  full_name TEXT NOT NULL CHECK (length(trim(full_name)) >= 2),"
    "  email TEXT NOT NULL UNIQUE COLLATE NOCASE,"
    "  password_hash TEXT NOT NULL,"
    "  password_salt TEXT NOT NULL,"
    "  created_at TEXT NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS sessions ("
    "  token_hash TEXT PRIMARY KEY,"
    "  user_id INTEGER NOT NULL,"
    "  created_at INTEGER NOT NULL,"
    "  expires_at INTEGER NOT NULL,"
    "  FOREIGN KEY (user_id) REFERENCES users(user_id) ON DELETE CASCADE"
    ");"
    "CREATE TABLE IF NOT EXISTS medicines ("
    "  medicine_id INTEGER PRIMARY KEY,"
    "  user_id INTEGER NOT NULL DEFAULT 0,"
    "  medicine_name TEXT NOT NULL CHECK (length(trim(medicine_name)) > 0),"
    "  quantity INTEGER NOT NULL CHECK (quantity >= 0),"
    "  expiry_date TEXT NOT NULL,"
    "  dosage_description TEXT DEFAULT '',"
    "  notes TEXT DEFAULT ''"
    ");"
    "CREATE TABLE IF NOT EXISTS dose_schedules ("
    "  dose_id INTEGER PRIMARY KEY,"
    "  user_id INTEGER NOT NULL DEFAULT 0,"
    "  medicine_id INTEGER NOT NULL,"
    "  scheduled_date_time TEXT NOT NULL,"
    "  status TEXT NOT NULL DEFAULT 'Pending' CHECK (status IN ('Pending', 'Taken', 'Missed')),"
    "  FOREIGN KEY (medicine_id) REFERENCES medicines(medicine_id) ON DELETE CASCADE"
    ");"
    "CREATE TABLE IF NOT EXISTS dose_history ("
    "  history_id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  user_id INTEGER NOT NULL DEFAULT 0,"
    "  dose_id INTEGER NOT NULL,"
    "  medicine_id INTEGER NOT NULL,"
    "  scheduled_date_time TEXT NOT NULL,"
    "  recorded_date_time TEXT NOT NULL,"
    "  status TEXT NOT NULL CHECK (status IN ('Taken', 'Missed')),"
    "  note TEXT DEFAULT '',"
    "  FOREIGN KEY (medicine_id) REFERENCES medicines(medicine_id) ON DELETE CASCADE"
    ");";

static const char *INDEX_SCHEMA_SQL =
    "CREATE INDEX IF NOT EXISTS idx_sessions_user ON sessions(user_id);"
    "CREATE INDEX IF NOT EXISTS idx_sessions_expires ON sessions(expires_at);"
    "CREATE INDEX IF NOT EXISTS idx_medicines_user ON medicines(user_id);"
    "CREATE INDEX IF NOT EXISTS idx_medicines_expiry ON medicines(expiry_date);"
    "CREATE INDEX IF NOT EXISTS idx_doses_user ON dose_schedules(user_id);"
    "CREATE INDEX IF NOT EXISTS idx_doses_scheduled ON dose_schedules(scheduled_date_time);"
    "CREATE INDEX IF NOT EXISTS idx_history_user ON dose_history(user_id);"
    "CREATE INDEX IF NOT EXISTS idx_history_dose ON dose_history(dose_id);";

static void setLastError(MedMateDB *db, const char *msg) {
    if (db == NULL) {
        return;
    }
    copyStringSafe(db->last_error, sizeof(db->last_error), msg ? msg : "");
}

static void captureSqliteError(MedMateDB *db) {
    if (db == NULL || db->conn == NULL) {
        return;
    }
    setLastError(db, sqlite3_errmsg(db->conn));
}

static DbResult mapSqliteStepError(MedMateDB *db, int rc) {
    captureSqliteError(db);
    if (rc == SQLITE_CONSTRAINT) {
        int ext = sqlite3_extended_errcode(db->conn);
        if (ext == SQLITE_CONSTRAINT_FOREIGNKEY) {
            return DB_ERR_FOREIGN_KEY;
        }
        return DB_ERR_CONFLICT;
    }
    return DB_ERR_SQL;
}

static DoseStatus parseDoseStatus(const char *str) {
    if (str == NULL) {
        return DOSE_PENDING;
    }
    if (compareStringsIgnoreCase(str, "Taken") == 0) {
        return DOSE_TAKEN;
    }
    if (compareStringsIgnoreCase(str, "Missed") == 0) {
        return DOSE_MISSED;
    }
    return DOSE_PENDING;
}

static DbResult ensureHeapCapacity(DoseMinHeap *heap, size_t min_capacity) {
    if (heap->capacity >= min_capacity && heap->data != NULL) {
        return DB_OK;
    }
    size_t new_cap = (heap->capacity > 0) ? heap->capacity * 2 : 32;
    while (new_cap < min_capacity) {
        new_cap *= 2;
    }
    Dose *grown = (Dose *)realloc(heap->data, sizeof(Dose) * new_cap);
    if (grown == NULL) {
        return DB_ERR_ALLOC;
    }
    heap->data = grown;
    heap->capacity = new_cap;
    return DB_OK;
}

static bool tableHasColumn(sqlite3 *conn, const char *table_name, const char *col_name) {
    char pragma_sql[128];
    snprintf(pragma_sql, sizeof(pragma_sql), "PRAGMA table_info(%s);", table_name);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(conn, pragma_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }

    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        if (name != NULL && strcmp(name, col_name) == 0) {
            found = true;
            break;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

static DbResult ensureUserIdColumn(MedMateDB *db, const char *table_name) {
    if (tableHasColumn(db->conn, table_name, "user_id")) {
        return DB_OK;
    }
    /* Existing pre-auth records stay assigned to user_id = 0, never exposed to real users (>=1). */
    char alter_sql[160];
    snprintf(alter_sql, sizeof(alter_sql),
             "ALTER TABLE %s ADD COLUMN user_id INTEGER NOT NULL DEFAULT 0;",
             table_name);
    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, alter_sql, NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }
    return DB_OK;
}

bool dbIsAvailable(void) {
    return true;
}

DbResult dbOpen(MedMateDB *db, const char *db_path) {
    if (db == NULL || db_path == NULL || db_path[0] == '\0') {
        return DB_ERR_INVALID_ARG;
    }
    db->conn = NULL;
    db->is_open = false;
    db->last_error[0] = '\0';
    copyStringSafe(db->db_path, sizeof(db->db_path), db_path);

    if (sqlite3_open(db_path, &db->conn) != SQLITE_OK) {
        captureSqliteError(db);
        if (db->conn != NULL) {
            sqlite3_close(db->conn);
            db->conn = NULL;
        }
        return DB_ERR_OPEN;
    }

    db->is_open = true;
    sqlite3_busy_timeout(db->conn, 5000);
    sqlite3_extended_result_codes(db->conn, 1);

    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, "PRAGMA foreign_keys = ON;", NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        dbClose(db);
        return DB_ERR_SQL;
    }
    return DB_OK;
}

DbResult dbInitializeSchema(MedMateDB *db) {
    if (db == NULL || !db->is_open || db->conn == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, BASE_SCHEMA_SQL, NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }

    /* Non-destructive migration for pre-authentication databases. */
    DbResult res = ensureUserIdColumn(db, "medicines");
    if (res != DB_OK) return res;
    res = ensureUserIdColumn(db, "dose_schedules");
    if (res != DB_OK) return res;
    res = ensureUserIdColumn(db, "dose_history");
    if (res != DB_OK) return res;

    if (sqlite3_exec(db->conn, INDEX_SCHEMA_SQL, NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }
    setLastError(db, "");
    return DB_OK;
}

void dbClose(MedMateDB *db) {
    if (db == NULL) {
        return;
    }
    if (db->conn != NULL) {
        sqlite3_close(db->conn);
        db->conn = NULL;
    }
    db->is_open = false;
}

DbResult dbBeginTransaction(MedMateDB *db) {
    if (db == NULL || !db->is_open || db->conn == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, "BEGIN IMMEDIATE TRANSACTION;", NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }
    return DB_OK;
}

DbResult dbCommitTransaction(MedMateDB *db) {
    if (db == NULL || !db->is_open || db->conn == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, "COMMIT;", NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }
    return DB_OK;
}

DbResult dbRollbackTransaction(MedMateDB *db) {
    if (db == NULL || !db->is_open || db->conn == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    char *err_msg = NULL;
    if (sqlite3_exec(db->conn, "ROLLBACK;", NULL, NULL, &err_msg) != SQLITE_OK) {
        setLastError(db, err_msg);
        sqlite3_free(err_msg);
        return DB_ERR_SQL;
    }
    return DB_OK;
}

/* ---------------- Users & Sessions ---------------- */

DbResult dbCreateUser(MedMateDB *db, User *user) {
    if (db == NULL || !db->is_open || user == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "INSERT INTO users (full_name, email, password_hash, password_salt, created_at) "
        "VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, user->full_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, user->email, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, user->password_hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, user->password_salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, user->created_at, -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else {
        user->user_id = (int)sqlite3_last_insert_rowid(db->conn);
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

static void readUserRow(sqlite3_stmt *stmt, User *out_user) {
    out_user->user_id = sqlite3_column_int(stmt, 0);
    copyStringSafe(out_user->full_name, sizeof(out_user->full_name),
                   (const char *)sqlite3_column_text(stmt, 1));
    copyStringSafe(out_user->email, sizeof(out_user->email),
                   (const char *)sqlite3_column_text(stmt, 2));
    copyStringSafe(out_user->password_hash, sizeof(out_user->password_hash),
                   (const char *)sqlite3_column_text(stmt, 3));
    copyStringSafe(out_user->password_salt, sizeof(out_user->password_salt),
                   (const char *)sqlite3_column_text(stmt, 4));
    copyStringSafe(out_user->created_at, sizeof(out_user->created_at),
                   (const char *)sqlite3_column_text(stmt, 5));
}

DbResult dbGetUserByEmail(MedMateDB *db, const char *email, User *out_user) {
    if (db == NULL || !db->is_open || email == NULL || out_user == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "SELECT user_id, full_name, email, password_hash, password_salt, created_at "
        "FROM users WHERE email = ? COLLATE NOCASE;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, email, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        readUserRow(stmt, out_user);
        setLastError(db, "");
        res = DB_OK;
    } else if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbGetUserById(MedMateDB *db, int user_id, User *out_user) {
    if (db == NULL || !db->is_open || user_id <= 0 || out_user == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "SELECT user_id, full_name, email, password_hash, password_salt, created_at "
        "FROM users WHERE user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, user_id);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        readUserRow(stmt, out_user);
        setLastError(db, "");
        res = DB_OK;
    } else if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbCreateSession(MedMateDB *db,
                         const char *token_hash,
                         int user_id,
                         long long created_at,
                         long long expires_at) {
    if (db == NULL || !db->is_open || token_hash == NULL || user_id <= 0) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "INSERT INTO sessions (token_hash, user_id, created_at, expires_at) "
        "VALUES (?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, token_hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, user_id);
    sqlite3_bind_int64(stmt, 3, (sqlite3_int64)created_at);
    sqlite3_bind_int64(stmt, 4, (sqlite3_int64)expires_at);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbGetSessionUser(MedMateDB *db,
                          const char *token_hash,
                          long long now_epoch,
                          User *out_user) {
    if (db == NULL || !db->is_open || token_hash == NULL || out_user == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "SELECT u.user_id, u.full_name, u.email, u.password_hash, u.password_salt, u.created_at "
        "FROM sessions s "
        "INNER JOIN users u ON u.user_id = s.user_id "
        "WHERE s.token_hash = ? AND s.expires_at > ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, token_hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)now_epoch);

    int rc = sqlite3_step(stmt);
    DbResult res = DB_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        readUserRow(stmt, out_user);
        setLastError(db, "");
        res = DB_OK;
    } else if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbDeleteSession(MedMateDB *db, const char *token_hash) {
    if (db == NULL || !db->is_open || token_hash == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "DELETE FROM sessions WHERE token_hash = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, token_hash, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    DbResult res = (rc == SQLITE_DONE) ? DB_OK : DB_ERR_SQL;
    if (res != DB_OK) {
        captureSqliteError(db);
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbDeleteExpiredSessions(MedMateDB *db, long long now_epoch) {
    if (db == NULL || !db->is_open) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "DELETE FROM sessions WHERE expires_at <= ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int64(stmt, 1, (sqlite3_int64)now_epoch);
    int rc = sqlite3_step(stmt);
    DbResult res = (rc == SQLITE_DONE) ? DB_OK : DB_ERR_SQL;
    if (res != DB_OK) {
        captureSqliteError(db);
    }
    sqlite3_finalize(stmt);
    return res;
}

/* ---------------- User-Scoped Medicines ---------------- */

DbResult dbInsertMedicineForUser(MedMateDB *db, int user_id, const Medicine *med) {
    if (db == NULL || !db->is_open || med == NULL || user_id < 0) {
        return DB_ERR_INVALID_ARG;
    }
    if (validateMedicineInput(med->medicine_id, med->medicine_name,
                              med->quantity, med->expiry_date) != MED_OK) {
        setLastError(db, "Invalid medicine input");
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "INSERT INTO medicines (medicine_id, user_id, medicine_name, quantity, expiry_date, dosage_description, notes) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, med->medicine_id);
    sqlite3_bind_int(stmt, 2, user_id);
    sqlite3_bind_text(stmt, 3, med->medicine_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, med->quantity);
    sqlite3_bind_text(stmt, 5, med->expiry_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, med->dosage_description, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, med->notes, -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbGetMedicineByIdForUser(MedMateDB *db, int user_id, int medicine_id, Medicine *out_med) {
    if (db == NULL || !db->is_open || user_id < 0 || medicine_id <= 0 || out_med == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "SELECT medicine_id, medicine_name, quantity, expiry_date, dosage_description, notes "
        "FROM medicines WHERE medicine_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, medicine_id);
    sqlite3_bind_int(stmt, 2, user_id);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_ERR_NOT_FOUND;

    if (rc == SQLITE_ROW) {
        out_med->medicine_id = sqlite3_column_int(stmt, 0);
        copyStringSafe(out_med->medicine_name, sizeof(out_med->medicine_name),
                       (const char *)sqlite3_column_text(stmt, 1));
        out_med->quantity = sqlite3_column_int(stmt, 2);
        copyStringSafe(out_med->expiry_date, sizeof(out_med->expiry_date),
                       (const char *)sqlite3_column_text(stmt, 3));
        copyStringSafe(out_med->dosage_description, sizeof(out_med->dosage_description),
                       (const char *)sqlite3_column_text(stmt, 4));
        copyStringSafe(out_med->notes, sizeof(out_med->notes),
                       (const char *)sqlite3_column_text(stmt, 5));
        out_med->next = NULL;
        setLastError(db, "");
        res = DB_OK;
    } else if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);
    return res;
}

DbResult dbUpdateMedicineForUser(MedMateDB *db, int user_id, const Medicine *med) {
    if (db == NULL || !db->is_open || user_id < 0 || med == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    if (validateMedicineInput(med->medicine_id, med->medicine_name,
                              med->quantity, med->expiry_date) != MED_OK) {
        setLastError(db, "Invalid medicine input");
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "UPDATE medicines SET medicine_name = ?, quantity = ?, expiry_date = ?, "
        "dosage_description = ?, notes = ? WHERE medicine_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, med->medicine_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, med->quantity);
    sqlite3_bind_text(stmt, 3, med->expiry_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, med->dosage_description, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, med->notes, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 6, med->medicine_id);
    sqlite3_bind_int(stmt, 7, user_id);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else if (sqlite3_changes(db->conn) == 0) {
        setLastError(db, "Medicine not found");
        res = DB_ERR_NOT_FOUND;
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbDeleteMedicineForUser(MedMateDB *db, int user_id, int medicine_id) {
    if (db == NULL || !db->is_open || user_id < 0 || medicine_id <= 0) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "DELETE FROM medicines WHERE medicine_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, medicine_id);
    sqlite3_bind_int(stmt, 2, user_id);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    } else if (sqlite3_changes(db->conn) == 0) {
        setLastError(db, "Medicine not found");
        res = DB_ERR_NOT_FOUND;
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbLoadMedicinesForUser(MedMateDB *db, int user_id, MedicineList *list) {
    if (db == NULL || !db->is_open || user_id < 0 || list == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "SELECT medicine_id, medicine_name, quantity, expiry_date, dosage_description, notes "
        "FROM medicines WHERE user_id = ? ORDER BY medicine_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(stmt, 1, user_id);

    MedicineList temp;
    initializeMedicineList(&temp);

    int rc;
    DbResult res = DB_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        int id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        int qty = sqlite3_column_int(stmt, 2);
        const char *expiry = (const char *)sqlite3_column_text(stmt, 3);
        const char *dosage = (const char *)sqlite3_column_text(stmt, 4);
        const char *notes = (const char *)sqlite3_column_text(stmt, 5);
        MedicineResult add_res = addMedicine(&temp, id, name, qty, expiry, dosage, notes);
        if (add_res != MED_OK && add_res != MED_ERR_DUPLICATE_ID) {
            setLastError(db, medicineResultToString(add_res));
            res = (add_res == MED_ERR_ALLOC) ? DB_ERR_ALLOC : DB_ERR_SQL;
            break;
        }
    }

    if (res == DB_OK && rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);

    if (res == DB_OK) {
        freeMedicineList(list);
        *list = temp;
        setLastError(db, "");
    } else {
        freeMedicineList(&temp);
    }
    return res;
}

DbResult dbGetNextMedicineId(MedMateDB *db, int *out_next_id) {
    if (db == NULL || !db->is_open || out_next_id == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "SELECT COALESCE(MAX(medicine_id), 0) + 1 FROM medicines;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    DbResult res = DB_ERR_SQL;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *out_next_id = sqlite3_column_int(stmt, 0);
        if (*out_next_id <= 0) {
            *out_next_id = 1;
        }
        res = DB_OK;
        setLastError(db, "");
    } else {
        captureSqliteError(db);
    }
    sqlite3_finalize(stmt);
    return res;
}

/* ---------------- User-Scoped Doses ---------------- */

DbResult dbInsertDoseForUser(MedMateDB *db, int user_id, const Dose *dose) {
    if (db == NULL || !db->is_open || user_id < 0 || dose == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    if (dose->dose_id <= 0 || dose->medicine_id <= 0 ||
        !isValidDateTime(dose->scheduled_date_time)) {
        setLastError(db, "Invalid dose input");
        return DB_ERR_INVALID_ARG;
    }

    const char *sql =
        "INSERT INTO dose_schedules (dose_id, user_id, medicine_id, scheduled_date_time, status) "
        "VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, dose->dose_id);
    sqlite3_bind_int(stmt, 2, user_id);
    sqlite3_bind_int(stmt, 3, dose->medicine_id);
    sqlite3_bind_text(stmt, 4, dose->scheduled_date_time, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, doseStatusToString(dose->status), -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbGetDoseByIdForUser(MedMateDB *db, int user_id, int dose_id, Dose *out_dose) {
    if (db == NULL || !db->is_open || user_id < 0 || dose_id <= 0 || out_dose == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql =
        "SELECT dose_id, medicine_id, scheduled_date_time, status "
        "FROM dose_schedules WHERE dose_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, dose_id);
    sqlite3_bind_int(stmt, 2, user_id);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_ERR_NOT_FOUND;

    if (rc == SQLITE_ROW) {
        out_dose->dose_id = sqlite3_column_int(stmt, 0);
        out_dose->medicine_id = sqlite3_column_int(stmt, 1);
        copyStringSafe(out_dose->scheduled_date_time, sizeof(out_dose->scheduled_date_time),
                       (const char *)sqlite3_column_text(stmt, 2));
        out_dose->status = parseDoseStatus((const char *)sqlite3_column_text(stmt, 3));
        setLastError(db, "");
        res = DB_OK;
    } else if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);
    return res;
}

DbResult dbUpdateDoseStatusForUser(MedMateDB *db, int user_id, int dose_id, DoseStatus status) {
    if (db == NULL || !db->is_open || user_id < 0 || dose_id <= 0) {
        return DB_ERR_INVALID_ARG;
    }
    if (status != DOSE_PENDING && status != DOSE_TAKEN && status != DOSE_MISSED) {
        return DB_ERR_INVALID_ARG;
    }

    const char *sql = "UPDATE dose_schedules SET status = ? WHERE dose_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_text(stmt, 1, doseStatusToString(status), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, dose_id);
    sqlite3_bind_int(stmt, 3, user_id);

    int rc = sqlite3_step(stmt);
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    } else if (sqlite3_changes(db->conn) == 0) {
        setLastError(db, "Dose not found");
        res = DB_ERR_NOT_FOUND;
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbDeleteDoseForUser(MedMateDB *db, int user_id, int dose_id) {
    if (db == NULL || !db->is_open || user_id < 0 || dose_id <= 0) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "DELETE FROM dose_schedules WHERE dose_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, dose_id);
    sqlite3_bind_int(stmt, 2, user_id);
    int rc = sqlite3_step(stmt);
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    } else if (sqlite3_changes(db->conn) == 0) {
        setLastError(db, "Dose not found");
        res = DB_ERR_NOT_FOUND;
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

static DbResult loadDosesWithQuery(MedMateDB *db, int user_id, DoseMinHeap *heap, const char *sql) {
    if (db == NULL || !db->is_open || user_id < 0 || heap == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(stmt, 1, user_id);

    size_t init_cap = (heap->capacity > 0) ? heap->capacity : 32;
    DoseMinHeap temp;
    if (initializeHeap(&temp, init_cap) != HEAP_OK) {
        sqlite3_finalize(stmt);
        return DB_ERR_ALLOC;
    }

    int rc;
    DbResult res = DB_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (isHeapFull(&temp)) {
            res = ensureHeapCapacity(&temp, temp.capacity * 2);
            if (res != DB_OK) {
                break;
            }
        }
        Dose dose;
        dose.dose_id = sqlite3_column_int(stmt, 0);
        dose.medicine_id = sqlite3_column_int(stmt, 1);
        copyStringSafe(dose.scheduled_date_time, sizeof(dose.scheduled_date_time),
                       (const char *)sqlite3_column_text(stmt, 2));
        dose.status = parseDoseStatus((const char *)sqlite3_column_text(stmt, 3));

        HeapResult hr = insertDose(&temp, &dose);
        if (hr != HEAP_OK && hr != HEAP_ERR_DUPLICATE_ID) {
            setLastError(db, heapResultToString(hr));
            res = DB_ERR_SQL;
            break;
        }
    }

    if (res == DB_OK && rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);

    if (res == DB_OK) {
        freeHeap(heap);
        *heap = temp;
        setLastError(db, "");
    } else {
        freeHeap(&temp);
    }
    return res;
}

DbResult dbLoadPendingDosesForUser(MedMateDB *db, int user_id, DoseMinHeap *heap) {
    return loadDosesWithQuery(
        db, user_id, heap,
        "SELECT dose_id, medicine_id, scheduled_date_time, status "
        "FROM dose_schedules WHERE user_id = ? AND status = 'Pending' "
        "ORDER BY scheduled_date_time ASC, dose_id ASC;");
}

DbResult dbGetAllDosesForUser(MedMateDB *db, int user_id, Dose **out_doses, size_t *out_count) {
    if (db == NULL || !db->is_open || user_id < 0 || out_doses == NULL || out_count == NULL) {
        return DB_ERR_INVALID_ARG;
    }

    *out_doses = NULL;
    *out_count = 0;

    const char *sql =
        "SELECT dose_id, medicine_id, scheduled_date_time, status "
        "FROM dose_schedules WHERE user_id = ? ORDER BY scheduled_date_time ASC, dose_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(stmt, 1, user_id);

    size_t cap = 0;
    size_t count = 0;
    Dose *arr = NULL;
    DbResult res = DB_OK;
    int rc;

    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (count >= cap) {
            size_t new_cap = (cap == 0) ? 16 : cap * 2;
            Dose *grown = (Dose *)realloc(arr, sizeof(Dose) * new_cap);
            if (grown == NULL) {
                res = DB_ERR_ALLOC;
                break;
            }
            arr = grown;
            cap = new_cap;
        }
        arr[count].dose_id = sqlite3_column_int(stmt, 0);
        arr[count].medicine_id = sqlite3_column_int(stmt, 1);
        copyStringSafe(arr[count].scheduled_date_time,
                       sizeof(arr[count].scheduled_date_time),
                       (const char *)sqlite3_column_text(stmt, 2));
        arr[count].status = parseDoseStatus((const char *)sqlite3_column_text(stmt, 3));
        count++;
    }

    if (res == DB_OK && rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);

    if (res == DB_OK) {
        *out_doses = arr;
        *out_count = count;
        setLastError(db, "");
    } else {
        free(arr);
    }
    return res;
}

DbResult dbGetNextDoseId(MedMateDB *db, int *out_next_id) {
    if (db == NULL || !db->is_open || out_next_id == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql = "SELECT COALESCE(MAX(dose_id), 0) + 1 FROM dose_schedules;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    DbResult res = DB_ERR_SQL;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *out_next_id = sqlite3_column_int(stmt, 0);
        if (*out_next_id <= 0) {
            *out_next_id = 1;
        }
        res = DB_OK;
        setLastError(db, "");
    } else {
        captureSqliteError(db);
    }
    sqlite3_finalize(stmt);
    return res;
}

/* ---------------- User-Scoped Dose History ---------------- */

DbResult dbInsertDoseHistoryForUser(MedMateDB *db, int user_id, const DoseHistoryEntry *entry) {
    if (db == NULL || !db->is_open || user_id < 0 || entry == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql =
        "INSERT INTO dose_history (user_id, dose_id, medicine_id, scheduled_date_time, recorded_date_time, status, note) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }

    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_int(stmt, 2, entry->dose_id);
    sqlite3_bind_int(stmt, 3, entry->medicine_id);
    sqlite3_bind_text(stmt, 4, entry->scheduled_date_time, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, entry->recorded_date_time, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, doseStatusToString(entry->status), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, entry->note, -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    int primary = rc & 0xFF;
    DbResult res = DB_OK;
    if (rc != SQLITE_DONE) {
        res = mapSqliteStepError(db, primary);
    } else {
        setLastError(db, "");
    }
    sqlite3_finalize(stmt);
    return res;
}

DbResult dbLoadDoseHistoryForUser(MedMateDB *db, int user_id, DoseHistoryList *history) {
    if (db == NULL || !db->is_open || user_id < 0 || history == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    const char *sql =
        "SELECT dose_id, medicine_id, scheduled_date_time, recorded_date_time, status, note "
        "FROM dose_history WHERE user_id = ? ORDER BY history_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        captureSqliteError(db);
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(stmt, 1, user_id);

    DoseHistoryList temp;
    initializeDoseHistory(&temp);

    int rc;
    DbResult res = DB_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        int dose_id = sqlite3_column_int(stmt, 0);
        int med_id = sqlite3_column_int(stmt, 1);
        const char *sched = (const char *)sqlite3_column_text(stmt, 2);
        const char *rec = (const char *)sqlite3_column_text(stmt, 3);
        DoseStatus status = parseDoseStatus((const char *)sqlite3_column_text(stmt, 4));
        const char *note = (const char *)sqlite3_column_text(stmt, 5);
        TrackerResult tr = recordDoseHistory(&temp, dose_id, med_id, sched, rec, status, note);
        if (tr != TRACKER_OK) {
            setLastError(db, trackerResultToString(tr));
            res = (tr == TRACKER_ERR_ALLOC) ? DB_ERR_ALLOC : DB_ERR_SQL;
            break;
        }
    }

    if (res == DB_OK && rc != SQLITE_DONE) {
        captureSqliteError(db);
        res = DB_ERR_SQL;
    }

    sqlite3_finalize(stmt);

    if (res == DB_OK) {
        freeDoseHistory(history);
        *history = temp;
        setLastError(db, "");
    } else {
        freeDoseHistory(&temp);
    }
    return res;
}

/* ---------------- Backward-Compatible Unscoped Wrappers (user_id = 0) ---------------- */

DbResult dbInsertMedicine(MedMateDB *db, const Medicine *med) {
    return dbInsertMedicineForUser(db, 0, med);
}
DbResult dbGetMedicineById(MedMateDB *db, int id, Medicine *out_med) {
    return dbGetMedicineByIdForUser(db, 0, id, out_med);
}
DbResult dbUpdateMedicine(MedMateDB *db, const Medicine *med) {
    return dbUpdateMedicineForUser(db, 0, med);
}
DbResult dbDeleteMedicine(MedMateDB *db, int id) {
    return dbDeleteMedicineForUser(db, 0, id);
}
DbResult dbLoadMedicines(MedMateDB *db, MedicineList *list) {
    return dbLoadMedicinesForUser(db, 0, list);
}
DbResult dbInsertDose(MedMateDB *db, const Dose *dose) {
    return dbInsertDoseForUser(db, 0, dose);
}
DbResult dbGetDoseById(MedMateDB *db, int id, Dose *out_dose) {
    return dbGetDoseByIdForUser(db, 0, id, out_dose);
}
DbResult dbUpdateDoseStatus(MedMateDB *db, int id, DoseStatus status) {
    return dbUpdateDoseStatusForUser(db, 0, id, status);
}
DbResult dbDeleteDose(MedMateDB *db, int id) {
    return dbDeleteDoseForUser(db, 0, id);
}
DbResult dbLoadDoses(MedMateDB *db, DoseMinHeap *heap) {
    return loadDosesWithQuery(
        db, 0, heap,
        "SELECT dose_id, medicine_id, scheduled_date_time, status "
        "FROM dose_schedules WHERE user_id = ? ORDER BY scheduled_date_time ASC, dose_id ASC;");
}
DbResult dbLoadPendingDoses(MedMateDB *db, DoseMinHeap *heap) {
    return dbLoadPendingDosesForUser(db, 0, heap);
}
DbResult dbGetAllDoses(MedMateDB *db, Dose **out_doses, size_t *out_count) {
    return dbGetAllDosesForUser(db, 0, out_doses, out_count);
}
DbResult dbInsertDoseHistory(MedMateDB *db, const DoseHistoryEntry *entry) {
    return dbInsertDoseHistoryForUser(db, 0, entry);
}
DbResult dbLoadDoseHistory(MedMateDB *db, DoseHistoryList *history) {
    return dbLoadDoseHistoryForUser(db, 0, history);
}

#else /* !MEDMATE_USE_SQLITE */

bool dbIsAvailable(void) { return false; }
DbResult dbOpen(MedMateDB *db, const char *p) { (void)p; if (db) { db->conn = NULL; db->is_open = false; db->db_path[0] = '\0'; db->last_error[0] = '\0'; } return DB_ERR_UNAVAILABLE; }
DbResult dbInitializeSchema(MedMateDB *db) { (void)db; return DB_ERR_UNAVAILABLE; }
void dbClose(MedMateDB *db) { if (db) { db->conn = NULL; db->is_open = false; } }
DbResult dbBeginTransaction(MedMateDB *db) { (void)db; return DB_ERR_UNAVAILABLE; }
DbResult dbCommitTransaction(MedMateDB *db) { (void)db; return DB_ERR_UNAVAILABLE; }
DbResult dbRollbackTransaction(MedMateDB *db) { (void)db; return DB_ERR_UNAVAILABLE; }
DbResult dbCreateUser(MedMateDB *db, User *u) { (void)db; (void)u; return DB_ERR_UNAVAILABLE; }
DbResult dbGetUserByEmail(MedMateDB *db, const char *e, User *u) { (void)db; (void)e; (void)u; return DB_ERR_UNAVAILABLE; }
DbResult dbGetUserById(MedMateDB *db, int id, User *u) { (void)db; (void)id; (void)u; return DB_ERR_UNAVAILABLE; }
DbResult dbCreateSession(MedMateDB *db, const char *t, int id, long long c, long long e) { (void)db; (void)t; (void)id; (void)c; (void)e; return DB_ERR_UNAVAILABLE; }
DbResult dbGetSessionUser(MedMateDB *db, const char *t, long long n, User *u) { (void)db; (void)t; (void)n; (void)u; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteSession(MedMateDB *db, const char *t) { (void)db; (void)t; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteExpiredSessions(MedMateDB *db, long long n) { (void)db; (void)n; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertMedicineForUser(MedMateDB *db, int u, const Medicine *m) { (void)db; (void)u; (void)m; return DB_ERR_UNAVAILABLE; }
DbResult dbGetMedicineByIdForUser(MedMateDB *db, int u, int id, Medicine *o) { (void)db; (void)u; (void)id; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbUpdateMedicineForUser(MedMateDB *db, int u, const Medicine *m) { (void)db; (void)u; (void)m; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteMedicineForUser(MedMateDB *db, int u, int id) { (void)db; (void)u; (void)id; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadMedicinesForUser(MedMateDB *db, int u, MedicineList *l) { (void)db; (void)u; (void)l; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertDoseForUser(MedMateDB *db, int u, const Dose *d) { (void)db; (void)u; (void)d; return DB_ERR_UNAVAILABLE; }
DbResult dbGetDoseByIdForUser(MedMateDB *db, int u, int id, Dose *o) { (void)db; (void)u; (void)id; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbUpdateDoseStatusForUser(MedMateDB *db, int u, int id, DoseStatus s) { (void)db; (void)u; (void)id; (void)s; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteDoseForUser(MedMateDB *db, int u, int id) { (void)db; (void)u; (void)id; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadPendingDosesForUser(MedMateDB *db, int u, DoseMinHeap *h) { (void)db; (void)u; (void)h; return DB_ERR_UNAVAILABLE; }
DbResult dbGetAllDosesForUser(MedMateDB *db, int u, Dose **o, size_t *c) { (void)db; (void)u; (void)o; (void)c; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertDoseHistoryForUser(MedMateDB *db, int u, const DoseHistoryEntry *e) { (void)db; (void)u; (void)e; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadDoseHistoryForUser(MedMateDB *db, int u, DoseHistoryList *h) { (void)db; (void)u; (void)h; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertMedicine(MedMateDB *db, const Medicine *m) { (void)db; (void)m; return DB_ERR_UNAVAILABLE; }
DbResult dbGetMedicineById(MedMateDB *db, int id, Medicine *o) { (void)db; (void)id; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbUpdateMedicine(MedMateDB *db, const Medicine *m) { (void)db; (void)m; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteMedicine(MedMateDB *db, int id) { (void)db; (void)id; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadMedicines(MedMateDB *db, MedicineList *l) { (void)db; (void)l; return DB_ERR_UNAVAILABLE; }
DbResult dbGetNextMedicineId(MedMateDB *db, int *o) { (void)db; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertDose(MedMateDB *db, const Dose *d) { (void)db; (void)d; return DB_ERR_UNAVAILABLE; }
DbResult dbGetDoseById(MedMateDB *db, int id, Dose *o) { (void)db; (void)id; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbUpdateDoseStatus(MedMateDB *db, int id, DoseStatus s) { (void)db; (void)id; (void)s; return DB_ERR_UNAVAILABLE; }
DbResult dbDeleteDose(MedMateDB *db, int id) { (void)db; (void)id; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadDoses(MedMateDB *db, DoseMinHeap *h) { (void)db; (void)h; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadPendingDoses(MedMateDB *db, DoseMinHeap *h) { (void)db; (void)h; return DB_ERR_UNAVAILABLE; }
DbResult dbGetAllDoses(MedMateDB *db, Dose **o, size_t *c) { (void)db; (void)o; (void)c; return DB_ERR_UNAVAILABLE; }
DbResult dbGetNextDoseId(MedMateDB *db, int *o) { (void)db; (void)o; return DB_ERR_UNAVAILABLE; }
DbResult dbInsertDoseHistory(MedMateDB *db, const DoseHistoryEntry *e) { (void)db; (void)e; return DB_ERR_UNAVAILABLE; }
DbResult dbLoadDoseHistory(MedMateDB *db, DoseHistoryList *h) { (void)db; (void)h; return DB_ERR_UNAVAILABLE; }

#endif /* MEDMATE_USE_SQLITE */
