#include "linked_list.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testEmptyListSafety(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(list.head == NULL);
    assert(list.count == 0);
    assert(searchMedicineById(&list, 1) == NULL);
    assert(searchMedicineByName(&list, "Aspirin") == NULL);
    assert(deleteMedicine(&list, 1) == MED_ERR_NOT_FOUND);
    assert(updateMedicine(&list, 1, "Aspirin", 10, "2027-01-01", "1 tab", "") == MED_ERR_NOT_FOUND);

    displayMedicines(&list);
    freeMedicineList(&list);
    printf("[PASS] linked_list: empty list safety\n");
}

static void testAddAndValidation(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(addMedicine(&list, 1, "Paracetamol", 20, "2027-05-10", "500mg", "After meals") == MED_OK);
    assert(addMedicine(&list, 2, "Amoxicillin", 14, "2026-12-25", "250mg", "Every 8h") == MED_OK);
    assert(addMedicine(&list, 3, "Ibuprofen", 12, "2027-03-01", "400mg", "") == MED_OK);
    assert(list.count == 3);

    /* Reject duplicate ID */
    assert(addMedicine(&list, 2, "DuplicateMed", 5, "2027-01-01", "1 tab", "") == MED_ERR_DUPLICATE_ID);
    /* Reject invalid ID / name / quantity / expiry date */
    assert(addMedicine(&list, 0, "ZeroId", 5, "2027-01-01", "", "") == MED_ERR_INVALID_ARG);
    assert(addMedicine(&list, -5, "NegId", 5, "2027-01-01", "", "") == MED_ERR_INVALID_ARG);
    assert(addMedicine(&list, 4, "   ", 5, "2027-01-01", "", "") == MED_ERR_INVALID_ARG);
    assert(addMedicine(&list, 4, "NegQty", -1, "2027-01-01", "", "") == MED_ERR_INVALID_ARG);
    assert(addMedicine(&list, 4, "BadDate", 5, "2026-02-30", "", "") == MED_ERR_INVALID_DATE);
    assert(list.count == 3);

    freeMedicineList(&list);
    assert(list.head == NULL && list.count == 0);
    printf("[PASS] linked_list: add multiple and validate inputs\n");
}

static void testSearchUpdateDelete(void) {
    MedicineList list;
    initializeMedicineList(&list);

    assert(addMedicine(&list, 10, "Vitamin C", 30, "2027-08-01", "500mg daily", "Morning") == MED_OK);
    assert(addMedicine(&list, 20, "Cetirizine", 10, "2027-02-15", "10mg", "Night") == MED_OK);
    assert(addMedicine(&list, 30, "Metformin", 60, "2027-11-30", "500mg", "With dinner") == MED_OK);

    /* Search by ID */
    Medicine *m = searchMedicineById(&list, 20);
    assert(m != NULL && strcmp(m->medicine_name, "Cetirizine") == 0);
    assert(searchMedicineById(&list, 999) == NULL);

    /* Search by name (case-insensitive) */
    m = searchMedicineByName(&list, "vitamin c");
    assert(m != NULL && m->medicine_id == 10);
    assert(searchMedicineByName(&list, "Unknown") == NULL);

    /* Update existing medicine */
    assert(updateMedicine(&list, 20, "Cetirizine HCl", 15, "2027-04-20",
                          "10mg once daily", "Updated note") == MED_OK);
    m = searchMedicineById(&list, 20);
    assert(m != NULL);
    assert(strcmp(m->medicine_name, "Cetirizine HCl") == 0);
    assert(m->quantity == 15);
    assert(strcmp(m->expiry_date, "2027-04-20") == 0);

    /* Delete middle, head, tail */
    assert(deleteMedicine(&list, 20) == MED_OK);
    assert(list.count == 2);
    assert(searchMedicineById(&list, 20) == NULL);

    assert(deleteMedicine(&list, 10) == MED_OK);
    assert(list.count == 1);
    assert(list.head != NULL && list.head->medicine_id == 30);

    assert(deleteMedicine(&list, 30) == MED_OK);
    assert(list.count == 0 && list.head == NULL);

    assert(deleteMedicine(&list, 30) == MED_ERR_NOT_FOUND);

    freeMedicineList(&list);
    printf("[PASS] linked_list: search, update, delete (head/middle/tail)\n");
}

int main(void) {
    testEmptyListSafety();
    testAddAndValidation();
    testSearchUpdateDelete();
    printf("All linked_list_test checks passed.\n");
    return 0;
}
