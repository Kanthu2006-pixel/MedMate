#include "database.h"
#include "dose_tracker.h"
#include "expiry.h"
#include "heap.h"
#include "linked_list.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TEST_DB_PATH = "build/test_medmate.db";

static void removeTestDb(void) {
    remove(TEST_DB_PATH);
}

static void testMedicineCrudAndConstraints(void) {
    removeTestDb();
    MedMateDB db;
    assert(dbIsAvailable() == true);
    assert(dbOpen(&db, TEST_DB_PATH) == DB_OK);
    assert(dbInitializeSchema(&db) == DB_OK);

    Medicine m1 = {1, "Amoxicillin 500mg", 14, "2027-01-15", "1 cap every 8h", "Full course", NULL};
    Medicine m2 = {2, "Paracetamol 500mg", 20, "2027-06-30", "1 tab after meal", "Fever", NULL};
    assert(dbInsertMedicine(&db, &m1) == DB_OK);
    assert(dbInsertMedicine(&db, &m2) == DB_OK);

    /* Reject duplicate primary key */
    Medicine dup = {1, "DupMed", 5, "2027-03-01", "", "", NULL};
    assert(dbInsertMedicine(&db, &dup) == DB_ERR_CONFLICT);

    /* Retrieve by ID */
    Medicine fetched;
    assert(dbGetMedicineById(&db, 1, &fetched) == DB_OK);
    assert(strcmp(fetched.medicine_name, "Amoxicillin 500mg") == 0);
    assert(fetched.quantity == 14);
    assert(dbGetMedicineById(&db, 999, &fetched) == DB_ERR_NOT_FOUND);

    /* Update existing and reject updating non-existent */
    m1.quantity = 10;
    copyStringSafe(m1.notes, sizeof(m1.notes), "Updated course note");
    assert(dbUpdateMedicine(&db, &m1) == DB_OK);
    assert(dbGetMedicineById(&db, 1, &fetched) == DB_OK);
    assert(fetched.quantity == 10);
    assert(strcmp(fetched.notes, "Updated course note") == 0);

    Medicine missing = {999, "Ghost", 1, "2027-01-01", "", "", NULL};
    assert(dbUpdateMedicine(&db, &missing) == DB_ERR_NOT_FOUND);

    /* Load into Linked List twice to prove reload never duplicates */
    MedicineList list;
    initializeMedicineList(&list);
    assert(dbLoadMedicines(&db, &list) == DB_OK);
    assert(list.count == 2);
    assert(dbLoadMedicines(&db, &list) == DB_OK);
    assert(list.count == 2);

    /* Delete medicine */
    assert(dbDeleteMedicine(&db, 2) == DB_OK);
    assert(dbDeleteMedicine(&db, 2) == DB_ERR_NOT_FOUND);
    assert(dbLoadMedicines(&db, &list) == DB_OK);
    assert(list.count == 1);

    freeMedicineList(&list);
    dbClose(&db);
    printf("[PASS] database: medicine CRUD, duplicate rejection, and safe reload\n");
}

static void testDoseHistoryFkAndPersistenceAcrossRestart(void) {
    removeTestDb();

    /* Session 1: write records and close DB */
    {
        MedMateDB db;
        assert(dbOpen(&db, TEST_DB_PATH) == DB_OK);
        assert(dbInitializeSchema(&db) == DB_OK);

        Medicine m = {10, "Vitamin D3", 8, "2027-05-01", "1 cap weekly", "With milk", NULL};
        assert(dbInsertMedicine(&db, &m) == DB_OK);

        /* Foreign key violation: medicine_id 999 does not exist */
        Dose orphan = {1, 999, "2026-12-20 09:00", DOSE_PENDING};
        assert(dbInsertDose(&db, &orphan) == DB_ERR_FOREIGN_KEY);

        Dose d1 = {1, 10, "2026-12-20 14:00", DOSE_PENDING};
        Dose d2 = {2, 10, "2026-12-20 08:00", DOSE_PENDING};
        Dose d3 = {3, 10, "2026-12-19 07:00", DOSE_TAKEN};
        assert(dbInsertDose(&db, &d1) == DB_OK);
        assert(dbInsertDose(&db, &d2) == DB_OK);
        assert(dbInsertDose(&db, &d3) == DB_OK);
        assert(dbInsertDose(&db, &d1) == DB_ERR_CONFLICT);

        /* Update dose status & insert history in a transaction */
        assert(dbBeginTransaction(&db) == DB_OK);
        assert(dbUpdateDoseStatus(&db, 2, DOSE_MISSED) == DB_OK);
        DoseHistoryEntry h = {2, 10, "2026-12-20 08:00", "2026-12-20 10:00",
                              DOSE_MISSED, MISSED_DOSE_ADVISORY, NULL};
        assert(dbInsertDoseHistory(&db, &h) == DB_OK);
        assert(dbCommitTransaction(&db) == DB_OK);

        /* Verify rollback leaves DB unchanged */
        assert(dbBeginTransaction(&db) == DB_OK);
        assert(dbUpdateDoseStatus(&db, 1, DOSE_TAKEN) == DB_OK);
        assert(dbRollbackTransaction(&db) == DB_OK);

        Dose check_d1;
        assert(dbGetDoseById(&db, 1, &check_d1) == DB_OK);
        assert(check_d1.status == DOSE_PENDING);

        dbClose(&db);
    }

    /* Session 2 (simulated restart): reopen and verify all persisted data */
    {
        MedMateDB db;
        assert(dbOpen(&db, TEST_DB_PATH) == DB_OK);
        assert(dbInitializeSchema(&db) == DB_OK);

        MedicineList list;
        DoseMinHeap pending_heap;
        DoseHistoryList history;
        initializeMedicineList(&list);
        assert(initializeHeap(&pending_heap, 8) == HEAP_OK);
        initializeDoseHistory(&history);

        assert(dbLoadMedicines(&db, &list) == DB_OK);
        assert(list.count == 1);
        assert(list.head->medicine_id == 10);

        /* Only Pending dose #1 should be loaded into pending Min Heap */
        assert(dbLoadPendingDoses(&db, &pending_heap) == DB_OK);
        assert(pending_heap.size == 1);
        Dose root;
        assert(peekEarliestDose(&pending_heap, &root) == HEAP_OK);
        assert(root.dose_id == 1 && root.status == DOSE_PENDING);

        /* All 3 doses retrievable via dbGetAllDoses */
        Dose *all = NULL;
        size_t all_count = 0;
        assert(dbGetAllDoses(&db, &all, &all_count) == DB_OK);
        assert(all_count == 3);
        free(all);

        /* History persisted */
        assert(dbLoadDoseHistory(&db, &history) == DB_OK);
        assert(history.count == 1);
        assert(history.head->status == DOSE_MISSED);

        /* Cascade delete medicine removes its doses & history */
        assert(dbDeleteMedicine(&db, 10) == DB_OK);
        assert(dbLoadPendingDoses(&db, &pending_heap) == DB_OK);
        assert(pending_heap.size == 0);
        assert(dbLoadDoseHistory(&db, &history) == DB_OK);
        assert(history.count == 0);

        freeMedicineList(&list);
        freeHeap(&pending_heap);
        freeDoseHistory(&history);
        dbClose(&db);
    }

    printf("[PASS] database: FK constraints, transactions, restart persistence, and cascade delete\n");
}

static void testDatabaseErrorHandling(void) {
    MedMateDB db;
    assert(dbOpen(&db, "nonexistent_dir_xyz/should_fail.db") == DB_ERR_OPEN);
    assert(db.is_open == false);

    /* Operations on closed DB must fail cleanly */
    Medicine m = {1, "Test", 1, "2027-01-01", "", "", NULL};
    assert(dbInsertMedicine(&db, &m) == DB_ERR_INVALID_ARG);

    /* Invalid medicine input rejected before SQLite write */
    removeTestDb();
    assert(dbOpen(&db, TEST_DB_PATH) == DB_OK);
    assert(dbInitializeSchema(&db) == DB_OK);
    Medicine bad = {1, "", -5, "bad-date", "", "", NULL};
    assert(dbInsertMedicine(&db, &bad) == DB_ERR_INVALID_ARG);
    dbClose(&db);

    removeTestDb();
    printf("[PASS] database: error handling for invalid path, closed DB, and bad input\n");
}

int main(void) {
    testMedicineCrudAndConstraints();
    testDoseHistoryFkAndPersistenceAcrossRestart();
    testDatabaseErrorHandling();
    printf("All database_test checks passed.\n");
    return 0;
}
