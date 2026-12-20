#include "heap.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testEmptyHeapBehavior(void) {
    DoseMinHeap heap;
    assert(initializeHeap(&heap, 4) == HEAP_OK);
    assert(isHeapEmpty(&heap));
    assert(!isHeapFull(&heap));

    Dose out;
    assert(peekEarliestDose(&heap, &out) == HEAP_ERR_EMPTY);
    assert(extractEarliestDose(&heap, &out) == HEAP_ERR_EMPTY);

    displayUpcomingDoses(&heap);
    freeHeap(&heap);
    printf("[PASS] heap: empty heap behavior\n");
}

static void testInsertRootAndAscendingExtract(void) {
    DoseMinHeap heap;
    assert(initializeHeap(&heap, 6) == HEAP_OK);

    Dose doses[] = {
        {1, 101, "2026-12-20 18:00", DOSE_PENDING},
        {2, 102, "2026-12-19 08:30", DOSE_PENDING},
        {3, 103, "2026-12-19 22:00", DOSE_PENDING},
        {4, 104, "2026-12-19 06:15", DOSE_PENDING},
        {5, 105, "2026-12-20 07:00", DOSE_PENDING},
        {6, 106, "2026-12-19 06:15", DOSE_PENDING}
    };

    const int expected_root_after_each[] = {1, 2, 2, 4, 4, 4};

    for (size_t i = 0; i < 6; i++) {
        assert(insertDose(&heap, &doses[i]) == HEAP_OK);
        Dose root;
        assert(peekEarliestDose(&heap, &root) == HEAP_OK);
        assert(root.dose_id == expected_root_after_each[i]);
    }

    /* Capacity limit check */
    assert(isHeapFull(&heap));
    Dose extra = {7, 107, "2026-12-19 01:00", DOSE_PENDING};
    assert(insertDose(&heap, &extra) == HEAP_ERR_FULL);

    /* Non-destructive display check */
    displayUpcomingDoses(&heap);
    assert(heap.size == 6);

    /* Extract in strict ascending chronological order (ties by dose_id) */
    const int expected_order[] = {4, 6, 2, 3, 5, 1};
    const char *prev_dt = NULL;
    for (size_t i = 0; i < 6; i++) {
        Dose extracted;
        assert(extractEarliestDose(&heap, &extracted) == HEAP_OK);
        assert(extracted.dose_id == expected_order[i]);
        if (prev_dt != NULL) {
            assert(compareDateTimeStrings(prev_dt, extracted.scheduled_date_time) <= 0);
        }
        prev_dt = extracted.scheduled_date_time;
    }

    assert(isHeapEmpty(&heap));
    freeHeap(&heap);
    printf("[PASS] heap: root invariant, capacity check, and ascending extract\n");
}

static void testValidationAndDuplicateProtection(void) {
    DoseMinHeap heap;
    assert(initializeHeap(&heap, 0) == HEAP_ERR_INVALID_ARG);
    assert(initializeHeap(&heap, 4) == HEAP_OK);

    Dose bad_dt = {1, 101, "2026-13-01 08:00", DOSE_PENDING};
    assert(insertDose(&heap, &bad_dt) == HEAP_ERR_INVALID_DATETIME);

    Dose good = {1, 101, "2026-12-19 09:00", DOSE_PENDING};
    assert(insertDose(&heap, &good) == HEAP_OK);
    assert(insertDose(&heap, &good) == HEAP_ERR_DUPLICATE_ID);

    assert(updateDoseStatusInHeap(&heap, 1, DOSE_TAKEN) == HEAP_OK);
    assert(updateDoseStatusInHeap(&heap, 99, DOSE_TAKEN) == HEAP_ERR_NOT_FOUND);

    freeHeap(&heap);
    printf("[PASS] heap: validation, duplicate ID, and status update\n");
}

int main(void) {
    testEmptyHeapBehavior();
    testInsertRootAndAscendingExtract();
    testValidationAndDuplicateProtection();
    printf("All heap_test checks passed.\n");
    return 0;
}
