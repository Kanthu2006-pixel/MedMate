#ifndef MEDMATE_DATABASE_H
#define MEDMATE_DATABASE_H

#include "auth.h"
#include "dose_tracker.h"
#include "heap.h"
#include "linked_list.h"

#include <stdbool.h>
#include <stddef.h>

#ifdef MEDMATE_USE_SQLITE
#include "sqlite3.h"
#endif

typedef enum DbResult {
    DB_OK = 0,
    DB_ERR_UNAVAILABLE = -1,
    DB_ERR_INVALID_ARG = -2,
    DB_ERR_OPEN = -3,
    DB_ERR_SQL = -4,
    DB_ERR_NOT_FOUND = -5,
    DB_ERR_CONFLICT = -6,
    DB_ERR_FOREIGN_KEY = -7,
    DB_ERR_ALLOC = -8
} DbResult;

typedef struct MedMateDB {
#ifdef MEDMATE_USE_SQLITE
    sqlite3 *conn;
#else
    void *conn;
#endif
    bool is_open;
    char db_path[260];
    char last_error[256];
} MedMateDB;

/* Returns true only if compiled with SQLite support (-DMEDMATE_USE_SQLITE). */
bool dbIsAvailable(void);

/* Connection lifecycle, schema creation/migration, and transactions. */
DbResult dbOpen(MedMateDB *db, const char *db_path);
DbResult dbInitializeSchema(MedMateDB *db);
void dbClose(MedMateDB *db);
const char *dbLastError(const MedMateDB *db);

DbResult dbBeginTransaction(MedMateDB *db);
DbResult dbCommitTransaction(MedMateDB *db);
DbResult dbRollbackTransaction(MedMateDB *db);

/* User accounts & sessions. */
DbResult dbCreateUser(MedMateDB *db, User *user);
DbResult dbGetUserByEmail(MedMateDB *db, const char *email, User *out_user);
DbResult dbGetUserById(MedMateDB *db, int user_id, User *out_user);

DbResult dbCreateSession(MedMateDB *db,
                         const char *token_hash,
                         int user_id,
                         long long created_at,
                         long long expires_at);
DbResult dbGetSessionUser(MedMateDB *db,
                          const char *token_hash,
                          long long now_epoch,
                          User *out_user);
DbResult dbDeleteSession(MedMateDB *db, const char *token_hash);
DbResult dbDeleteExpiredSessions(MedMateDB *db, long long now_epoch);

/* User-scoped Medicine CRUD operations (SQLite <-> Linked List). */
DbResult dbInsertMedicineForUser(MedMateDB *db, int user_id, const Medicine *med);
DbResult dbGetMedicineByIdForUser(MedMateDB *db, int user_id, int medicine_id, Medicine *out_med);
DbResult dbUpdateMedicineForUser(MedMateDB *db, int user_id, const Medicine *med);
DbResult dbDeleteMedicineForUser(MedMateDB *db, int user_id, int medicine_id);
DbResult dbLoadMedicinesForUser(MedMateDB *db, int user_id, MedicineList *list);

/* User-scoped Dose schedule CRUD operations (SQLite <-> Min Heap). */
DbResult dbInsertDoseForUser(MedMateDB *db, int user_id, const Dose *dose);
DbResult dbGetDoseByIdForUser(MedMateDB *db, int user_id, int dose_id, Dose *out_dose);
DbResult dbUpdateDoseStatusForUser(MedMateDB *db, int user_id, int dose_id, DoseStatus status);
DbResult dbDeleteDoseForUser(MedMateDB *db, int user_id, int dose_id);
DbResult dbLoadPendingDosesForUser(MedMateDB *db, int user_id, DoseMinHeap *heap);
DbResult dbGetAllDosesForUser(MedMateDB *db, int user_id, Dose **out_doses, size_t *out_count);

/* User-scoped Dose history persistence. */
DbResult dbInsertDoseHistoryForUser(MedMateDB *db, int user_id, const DoseHistoryEntry *entry);
DbResult dbLoadDoseHistoryForUser(MedMateDB *db, int user_id, DoseHistoryList *history);

/* Legacy unscoped helpers (default to user_id = 0 for Phase 1/2 unit tests). */
DbResult dbInsertMedicine(MedMateDB *db, const Medicine *med);
DbResult dbGetMedicineById(MedMateDB *db, int medicine_id, Medicine *out_med);
DbResult dbUpdateMedicine(MedMateDB *db, const Medicine *med);
DbResult dbDeleteMedicine(MedMateDB *db, int medicine_id);
DbResult dbLoadMedicines(MedMateDB *db, MedicineList *list);
DbResult dbGetNextMedicineId(MedMateDB *db, int *out_next_id);

DbResult dbInsertDose(MedMateDB *db, const Dose *dose);
DbResult dbGetDoseById(MedMateDB *db, int dose_id, Dose *out_dose);
DbResult dbUpdateDoseStatus(MedMateDB *db, int dose_id, DoseStatus status);
DbResult dbDeleteDose(MedMateDB *db, int dose_id);
DbResult dbLoadDoses(MedMateDB *db, DoseMinHeap *heap);
DbResult dbLoadPendingDoses(MedMateDB *db, DoseMinHeap *heap);
DbResult dbGetAllDoses(MedMateDB *db, Dose **out_doses, size_t *out_count);
DbResult dbGetNextDoseId(MedMateDB *db, int *out_next_id);

DbResult dbInsertDoseHistory(MedMateDB *db, const DoseHistoryEntry *entry);
DbResult dbLoadDoseHistory(MedMateDB *db, DoseHistoryList *history);

const char *dbResultToString(DbResult result);

#endif /* MEDMATE_DATABASE_H */
