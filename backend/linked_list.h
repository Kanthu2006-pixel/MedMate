#ifndef MEDMATE_LINKED_LIST_H
#define MEDMATE_LINKED_LIST_H

#include "medicine.h"

#include <stddef.h>

typedef struct MedicineList {
    Medicine *head;
    size_t count;
} MedicineList;

/* Core singly linked list operations for MedMate medicines. */
void initializeMedicineList(MedicineList *list);

MedicineResult addMedicine(MedicineList *list,
                           int medicine_id,
                           const char *medicine_name,
                           int quantity,
                           const char *expiry_date,
                           const char *dosage_description,
                           const char *notes);

void displayMedicines(const MedicineList *list);

Medicine *searchMedicineById(const MedicineList *list, int medicine_id);
Medicine *searchMedicineByName(const MedicineList *list, const char *medicine_name);

MedicineResult updateMedicine(MedicineList *list,
                              int medicine_id,
                              const char *medicine_name,
                              int quantity,
                              const char *expiry_date,
                              const char *dosage_description,
                              const char *notes);

MedicineResult deleteMedicine(MedicineList *list, int medicine_id);

void freeMedicineList(MedicineList *list);

#endif /* MEDMATE_LINKED_LIST_H */
