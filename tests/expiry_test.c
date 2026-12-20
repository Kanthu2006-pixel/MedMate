#include "expiry.h"
#include "linked_list.h"
#include "search_sort.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testLeapYearAndDateValidation(void) {
    assert(isLeapYear(2024) == true);
    assert(isLeapYear(2000) == true);
    assert(isLeapYear(1900) == false);
    assert(isLeapYear(2026) == false);

    assert(isValidExpiryDate("2024-02-29") == true);
    assert(isValidExpiryDate("2000-02-29") == true);
    assert(isValidExpiryDate("2026-02-29") == false);
    assert(isValidExpiryDate("1900-02-29") == false);
    assert(isValidExpiryDate("2026-04-31") == false);
    assert(isValidExpiryDate("2026-13-01") == false);
    assert(isValidExpiryDate("2026-00-10") == false);
    assert(isValidExpiryDate("26-12-19") == false);
    assert(isValidExpiryDate("2026/12/19") == false);
    assert(isValidExpiryDate("2026-12-19") == true);

    int days = 0;
    assert(daysBetweenDates("2024-02-28", "2024-03-01", &days) == true);
    assert(days == 2); /* 2024 is a leap year */
    assert(daysBetweenDates("2026-02-28", "2026-03-01", &days) == true);
    assert(days == 1); /* 2026 is not a leap year */

    printf("[PASS] expiry: leap-year rules, validation, and day arithmetic\n");
}

static void testExpiryClassification(void) {
    const char *ref = "2026-12-19";

    /* Expired */
    assert(classifyExpiry("2026-12-18", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_EXPIRED);
    assert(classifyExpiry("2025-01-01", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_EXPIRED);

    /* Near Expiry (0..7 days inclusive) */
    assert(classifyExpiry("2026-12-19", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_NEAR_EXPIRY);
    assert(classifyExpiry("2026-12-23", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_NEAR_EXPIRY);
    assert(classifyExpiry("2026-12-26", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_NEAR_EXPIRY);

    /* Valid (> 7 days) */
    assert(classifyExpiry("2026-12-27", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_VALID);
    assert(classifyExpiry("2027-06-15", ref, DEFAULT_NEAR_EXPIRY_DAYS) == EXPIRY_VALID);

    /* Custom threshold */
    assert(classifyExpiry("2026-12-29", ref, 14) == EXPIRY_NEAR_EXPIRY);
    assert(classifyExpiry("2026-12-22", ref, 2) == EXPIRY_VALID);

    /* Invalid */
    assert(classifyExpiry("bad-date", ref, 7) == EXPIRY_INVALID);
    assert(classifyExpiry("2026-12-25", ref, -1) == EXPIRY_INVALID);

    printf("[PASS] expiry: valid / near-expiry / expired classification\n");
}

static void testSortingByExpiryAndReport(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(addMedicine(&list, 1, "ValidMed", 10, "2027-03-01", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 2, "ExpiredMed", 5, "2026-12-01", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 3, "NearMed", 8, "2026-12-22", "1 tab", "") == MED_OK);
    assert(addMedicine(&list, 4, "BoundaryMed", 4, "2026-12-26", "1 tab", "") == MED_OK);

    sortMedicineListByExpiry(&list);

    const char *expected_dates[] = {
        "2026-12-01", "2026-12-22", "2026-12-26", "2027-03-01"
    };
    Medicine *curr = list.head;
    for (size_t i = 0; i < 4; i++) {
        assert(curr != NULL);
        assert(strcmp(curr->expiry_date, expected_dates[i]) == 0);
        curr = curr->next;
    }

    size_t valid = 0, near_exp = 0, expired = 0;
    countByExpiryStatus(&list, "2026-12-19", 7, &valid, &near_exp, &expired);
    assert(expired == 1 && near_exp == 2 && valid == 1);

    displayExpiryReport(&list, "2026-12-19", 7);
    freeMedicineList(&list);
    printf("[PASS] expiry: sorting by expiry and summary report\n");
}

int main(void) {
    testLeapYearAndDateValidation();
    testExpiryClassification();
    testSortingByExpiryAndReport();
    printf("All expiry_test checks passed.\n");
    return 0;
}
