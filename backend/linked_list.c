#include "linked_list.h"

#include <stdio.h>
#include <stdlib.h>

void initializeMedicineList(MedicineList *list) {
    if (list == NULL) {
        return;
    }
    list->head = NULL;
    list->count = 0;
}

MedicineResult addMedicine(MedicineList *list,
                           int medicine_id,
                           const char *medicine_name,
                           int quantity,
                           const char *expiry_date,
                           const char *dosage_description,
                           const char *notes) {
    if (list == NULL) {
        return MED_ERR_INVALID_ARG;
    }

    MedicineResult valid = validateMedicineInput(medicine_id, medicine_name, quantity, expiry_date);
    if (valid != MED_OK) {
        return valid;
    }

    /* Enforce unique medicine IDs. */
    if (searchMedicineById(list, medicine_id) != NULL) {
        return MED_ERR_DUPLICATE_ID;
    }

    Medicine *node = createMedicineNode(medicine_id, medicine_name, quantity,
                                        expiry_date, dosage_description, notes);
    if (node == NULL) {
        return MED_ERR_ALLOC;
    }

    /* Append at tail to preserve insertion order. */
    if (list->head == NULL) {
        list->head = node;
    } else {
        Medicine *curr = list->head;
        while (curr->next != NULL) {
            curr = curr->next;
        }
        curr->next = node;
    }

    list->count++;
    return MED_OK;
}

void displayMedicines(const MedicineList *list) {
    if (list == NULL || list->head == NULL) {
        printf("No medicines in inventory.\n");
        return;
    }

    printf("%-5s | %-22s | %-5s | %-10s | %-20s | %s\n",
           "ID", "Medicine Name", "Qty", "Expiry", "Dosage", "Notes");
    printf("------+------------------------+-------+------------+----------------------+------\n");

    const Medicine *curr = list->head;
    while (curr != NULL) {
        printMedicine(curr);
        curr = curr->next;
    }
    printf("Total medicines: %lu\n", (unsigned long)list->count);
}

Medicine *searchMedicineById(const MedicineList *list, int medicine_id) {
    if (list == NULL || medicine_id <= 0) {
        return NULL;
    }

    Medicine *curr = list->head;
    while (curr != NULL) {
        if (curr->medicine_id == medicine_id) {
            return curr;
        }
        curr = curr->next;
    }
    return NULL;
}

Medicine *searchMedicineByName(const MedicineList *list, const char *medicine_name) {
    if (list == NULL || medicine_name == NULL || medicine_name[0] == '\0') {
        return NULL;
    }

    Medicine *curr = list->head;
    while (curr != NULL) {
        if (compareStringsIgnoreCase(curr->medicine_name, medicine_name) == 0) {
            return curr;
        }
        curr = curr->next;
    }
    return NULL;
}

MedicineResult updateMedicine(MedicineList *list,
                              int medicine_id,
                              const char *medicine_name,
                              int quantity,
                              const char *expiry_date,
                              const char *dosage_description,
                              const char *notes) {
    if (list == NULL) {
        return MED_ERR_INVALID_ARG;
    }

    MedicineResult valid = validateMedicineInput(medicine_id, medicine_name, quantity, expiry_date);
    if (valid != MED_OK) {
        return valid;
    }

    Medicine *target = searchMedicineById(list, medicine_id);
    if (target == NULL) {
        return MED_ERR_NOT_FOUND;
    }

    updateMedicineFields(target, medicine_name, quantity, expiry_date, dosage_description, notes);
    return MED_OK;
}

MedicineResult deleteMedicine(MedicineList *list, int medicine_id) {
    if (list == NULL || medicine_id <= 0) {
        return MED_ERR_INVALID_ARG;
    }

    Medicine *prev = NULL;
    Medicine *curr = list->head;

    while (curr != NULL) {
        if (curr->medicine_id == medicine_id) {
            if (prev == NULL) {
                list->head = curr->next;
            } else {
                prev->next = curr->next;
            }
            free(curr);
            list->count--;
            return MED_OK;
        }
        prev = curr;
        curr = curr->next;
    }

    return MED_ERR_NOT_FOUND;
}

void freeMedicineList(MedicineList *list) {
    if (list == NULL) {
        return;
    }

    Medicine *curr = list->head;
    while (curr != NULL) {
        Medicine *next = curr->next;
        free(curr);
        curr = next;
    }
    list->head = NULL;
    list->count = 0;
}
