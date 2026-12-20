#ifndef MEDMATE_MEDICINE_H
#define MEDMATE_MEDICINE_H

#include "expiry.h"

#include <stdbool.h>
#include <stddef.h>

#define MEDICINE_NAME_MAX 100
#define DOSAGE_MAX 128
#define NOTES_MAX 256

typedef enum MedicineResult {
    MED_OK = 0,
    MED_ERR_INVALID_ARG = -1,
    MED_ERR_DUPLICATE_ID = -2,
    MED_ERR_INVALID_DATE = -3,
    MED_ERR_NOT_FOUND = -4,
    MED_ERR_ALLOC = -5
} MedicineResult;

typedef struct Medicine {
    int medicine_id;
    char medicine_name[MEDICINE_NAME_MAX];
    int quantity;
    char expiry_date[DATE_STR_MAX];
    char dosage_description[DOSAGE_MAX];
    char notes[NOTES_MAX];
    struct Medicine *next;
} Medicine;

/* Validation and utility helpers. */
MedicineResult validateMedicineInput(int medicine_id,
                                     const char *medicine_name,
                                     int quantity,
                                     const char *expiry_date);

Medicine *createMedicineNode(int medicine_id,
                             const char *medicine_name,
                             int quantity,
                             const char *expiry_date,
                             const char *dosage_description,
                             const char *notes);

void updateMedicineFields(Medicine *med,
                          const char *medicine_name,
                          int quantity,
                          const char *expiry_date,
                          const char *dosage_description,
                          const char *notes);

void copyStringSafe(char *dest, size_t dest_size, const char *src);
int compareStringsIgnoreCase(const char *a, const char *b);
bool containsStringIgnoreCase(const char *haystack, const char *needle);
void printMedicine(const Medicine *med);
const char *medicineResultToString(MedicineResult result);

#endif /* MEDMATE_MEDICINE_H */
