#include "database.h"
#include "dose_tracker.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testMarkTakenAndOverdueProtection(void) {
    DoseMinHeap heap;
    DoseHistoryList history;
    assert(initializeHeap(&heap, 10) == HEAP_OK);
    initializeDoseHistory(&history);

    Dose d1 = {1, 101, "2026-12-19 08:00", DOSE_PENDING}; /* Will be taken on time */
    Dose d2 = {2, 102, "2026-12-19 09:00", DOSE_PENDING}; /* Will be overdue by 90 min */
    Dose d3 = {3, 103, "2026-12-19 10:00", DOSE_PENDING}; /* Within 60-min grace at 10:30 */
    Dose d4 = {4, 104, "2026-12-19 14:00", DOSE_PENDING}; /* Future dose */

    assert(insertDose(&heap, &d1) == HEAP_OK);
    assert(insertDose(&heap, &d2) == HEAP_OK);
    assert(insertDose(&heap, &d3) == HEAP_OK);
    assert(insertDose(&heap, &d4) == HEAP_OK);

    /* Mark Dose #1 as taken */
    assert(markDoseAsTaken(&heap, &history, 1, "2026-12-19 08:05") == TRACKER_OK);
    /* Trying to mark an already taken dose fails cleanly */
    assert(markDoseAsTaken(&heap, &history, 1, "2026-12-19 08:10") == TRACKER_ERR_ALREADY_COMPLETED);

    /* Detect overdue at 10:30 with 60-minute grace period */
    Dose overdue[10];
    size_t overdue_count = detectOverdueDoses(&heap, "2026-12-19 10:30", 60, overdue, 10);
    assert(overdue_count == 1);
    assert(overdue[0].dose_id == 2); /* Taken Dose #1 MUST NOT be overdue */

    /* Mark overdue doses as missed */
    size_t marked_missed = 0;
    assert(processMissedDoses(&heap, &history, "2026-12-19 10:30", 60, &marked_missed) == TRACKER_OK);
    assert(marked_missed == 1);

    /* Verify final statuses */
    size_t idx = 0;
    assert(findDoseIndexInHeap(&heap, 1, &idx) && heap.data[idx].status == DOSE_TAKEN);
    assert(findDoseIndexInHeap(&heap, 2, &idx) && heap.data[idx].status == DOSE_MISSED);
    assert(findDoseIndexInHeap(&heap, 3, &idx) && heap.data[idx].status == DOSE_PENDING);
    assert(findDoseIndexInHeap(&heap, 4, &idx) && heap.data[idx].status == DOSE_PENDING);

    /* Re-running missed check does not double-mark or alter taken doses */
    size_t marked_again = 0;
    assert(processMissedDoses(&heap, &history, "2026-12-19 10:30", 60, &marked_again) == TRACKER_OK);
    assert(marked_again == 0);

    /* Verify history recorded safe advisory note (never advises double dose) */
    assert(history.count == 2);
    assert(history.head->dose_id == 1 && history.head->status == DOSE_TAKEN);
    assert(history.tail->dose_id == 2 && history.tail->status == DOSE_MISSED);
    assert(strstr(history.tail->note, "Do not take an extra or double dose") != NULL);

    displayDoseHistory(&history);
    freeDoseHistory(&history);
    freeHeap(&heap);
    printf("[PASS] dose_tracker: mark taken, overdue detection, missed advisory, completed protection\n");
}

static void testProcessReminderAndDbStatus(void) {
    DoseMinHeap heap;
    ReminderQueue queue;
    DoseHistoryList history;
    assert(initializeHeap(&heap, 5) == HEAP_OK);
    initializeQueue(&queue);
    initializeDoseHistory(&history);

    Dose d = {10, 201, "2026-12-19 12:00", DOSE_PENDING};
    Reminder r = {10, 201, "Time for Med #201", "2026-12-19 12:00"};
    assert(insertDose(&heap, &d) == HEAP_OK);
    assert(enqueueReminder(&queue, &r) == QUEUE_OK);

    Reminder processed;
    assert(processNextReminder(&queue, &heap, &history, DOSE_TAKEN,
                               "2026-12-19 12:04", &processed) == TRACKER_OK);
    assert(processed.dose_id == 10);
    assert(isQueueEmpty(&queue));

    size_t idx = 0;
    assert(findDoseIndexInHeap(&heap, 10, &idx) && heap.data[idx].status == DOSE_TAKEN);
    assert(history.count == 1);

    /* Empty queue handling */
    assert(processNextReminder(&queue, &heap, &history, DOSE_TAKEN,
                               "2026-12-19 12:05", &processed) == TRACKER_ERR_QUEUE_EMPTY);

    /* Verify honest SQLite availability reporting */
    MedMateDB db;
#ifdef MEDMATE_USE_SQLITE
    assert(dbIsAvailable() == true);
    (void)db;
#else
    assert(dbIsAvailable() == false);
    assert(dbOpen(&db, "database/medmate.db") == DB_ERR_UNAVAILABLE);
#endif

    freeDoseHistory(&history);
    freeQueue(&queue);
    freeHeap(&heap);
    printf("[PASS] dose_tracker: reminder processing and honest SQLite availability check\n");
}

int main(void) {
    testMarkTakenAndOverdueProtection();
    testProcessReminderAndDbStatus();
    printf("All dose_tracker_test checks passed.\n");
    return 0;
}
