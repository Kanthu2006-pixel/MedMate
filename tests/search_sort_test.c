#include "linked_list.h"
#include "search_sort.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testLinearSearch(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(addMedicine(&list, 1, "FirstMed", 10, "2027-05-01", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 2, "Amoxicillin 500mg", 14, "2026-12-25", "1 cap", "") == MED_OK);
    assert(addMedicine(&list, 3, "Amoxicillin 250mg", 10, "2027-01-10", "1 cap", "") == MED_OK);
    assert(addMedicine(&list, 4, "LastMed", 5, "2026-12-20", "1 tab", "") == MED_OK);

    /* Existing first, middle, and last medicines */
    Medicine *first = linearSearchById(&list, 1);
    assert(first != NULL && strcmp(first->medicine_name, "FirstMed") == 0);

    Medicine *last = linearSearchById(&list, 4);
    assert(last != NULL && strcmp(last->medicine_name, "LastMed") == 0);

    Medicine *by_name = linearSearchByName(&list, "amoxicillin 500mg");
    assert(by_name != NULL && by_name->medicine_id == 2);

    /* Non-existing medicine */
    assert(linearSearchById(&list, 999) == NULL);
    assert(linearSearchByName(&list, "NonExistent") == NULL);

    /* Partial substring search */
    Medicine *matches[4];
    size_t count = linearSearchByNameContains(&list, "amox", matches, 4);
    assert(count == 2);
    assert(matches[0]->medicine_id == 2);
    assert(matches[1]->medicine_id == 3);

    freeMedicineList(&list);
    printf("[PASS] search_sort: linear search (first/last/missing/substring)\n");
}

static void testInsertionSortArrayAndList(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(addMedicine(&list, 10, "MedA", 5, "2028-01-01", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 11, "MedB", 5, "2026-11-15", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 12, "MedC", 5, "2027-02-28", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 13, "MedD", 5, "2026-11-15", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 14, "MedE", 5, "2027-01-05", "1 tab", "") == MED_OK);

    /* Non-destructive array Insertion Sort */
    Medicine *sorted_ptrs[5];
    size_t n = getMedicinesSortedByExpiry(&list, sorted_ptrs, 5);
    assert(n == 5);
    const int expected_ids[] = {11, 13, 14, 12, 10};
    for (size_t i = 0; i < 5; i++) {
        assert(sorted_ptrs[i]->medicine_id == expected_ids[i]);
    }
    /* Original list order unchanged */
    assert(list.head->medicine_id == 10);

    /* In-place linked-list Insertion Sort */
    sortMedicineListByExpiry(&list);
    Medicine *curr = list.head;
    for (size_t i = 0; i < 5; i++) {
        assert(curr != NULL);
        assert(curr->medicine_id == expected_ids[i]);
        curr = curr->next;
    }

    freeMedicineList(&list);
    printf("[PASS] search_sort: array and linked-list insertion sort\n");
}

int main(void) {
    testLinearSearch();
    testInsertionSortArrayAndList();
    printf("All search_sort_test checks passed.\n");
    return 0;
}
