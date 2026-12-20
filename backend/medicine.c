#include "medicine.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool isBlankString(const char *str) {
    if (str == NULL) {
        return true;
    }
    while (*str != '\0') {
        if (!isspace((unsigned char)*str)) {
            return false;
        }
        str++;
    }
    return true;
}

void copyStringSafe(char *dest, size_t dest_size, const char *src) {
    if (dest == NULL || dest_size == 0) {
        return;
    }
    if (src == NULL) {
        dest[0] = '\0';
        return;
    }
    snprintf(dest, dest_size, "%s", src);
}

int compareStringsIgnoreCase(const char *a, const char *b) {
    if (a == NULL && b == NULL) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }
    while (*a != '\0' && *b != '\0') {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

bool containsStringIgnoreCase(const char *haystack, const char *needle) {
    if (haystack == NULL || needle == NULL || *needle == '\0') {
        return false;
    }
    size_t needle_len = strlen(needle);
    for (size_t i = 0; haystack[i] != '\0'; i++) {
        size_t j = 0;
        while (j < needle_len && haystack[i + j] != '\0' &&
               tolower((unsigned char)haystack[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == needle_len) {
            return true;
        }
    }
    return false;
}

MedicineResult validateMedicineInput(int medicine_id,
                                     const char *medicine_name,
                                     int quantity,
                                     const char *expiry_date) {
    if (medicine_id <= 0 || isBlankString(medicine_name) || quantity < 0) {
        return MED_ERR_INVALID_ARG;
    }
    if (!isValidExpiryDate(expiry_date)) {
        return MED_ERR_INVALID_DATE;
    }
    return MED_OK;
}

Medicine *createMedicineNode(int medicine_id,
                             const char *medicine_name,
                             int quantity,
                             const char *expiry_date,
                             const char *dosage_description,
                             const char *notes) {
    if (validateMedicineInput(medicine_id, medicine_name, quantity, expiry_date) != MED_OK) {
        return NULL;
    }

    Medicine *node = (Medicine *)malloc(sizeof(Medicine));
    if (node == NULL) {
        return NULL;
    }

    node->medicine_id = medicine_id;
    copyStringSafe(node->medicine_name, sizeof(node->medicine_name), medicine_name);
    node->quantity = quantity;
    copyStringSafe(node->expiry_date, sizeof(node->expiry_date), expiry_date);
    copyStringSafe(node->dosage_description, sizeof(node->dosage_description), dosage_description);
    copyStringSafe(node->notes, sizeof(node->notes), notes);
    node->next = NULL;

    return node;
}

void updateMedicineFields(Medicine *med,
                          const char *medicine_name,
                          int quantity,
                          const char *expiry_date,
                          const char *dosage_description,
                          const char *notes) {
    if (med == NULL) {
        return;
    }
    copyStringSafe(med->medicine_name, sizeof(med->medicine_name), medicine_name);
    med->quantity = quantity;
    copyStringSafe(med->expiry_date, sizeof(med->expiry_date), expiry_date);
    copyStringSafe(med->dosage_description, sizeof(med->dosage_description), dosage_description);
    copyStringSafe(med->notes, sizeof(med->notes), notes);
}

void printMedicine(const Medicine *med) {
    if (med == NULL) {
        printf("(null medicine)\n");
        return;
    }
    printf("%-5d | %-22.22s | %5d | %-10s | %-20.20s | %s\n",
           med->medicine_id,
           med->medicine_name,
           med->quantity,
           med->expiry_date,
           med->dosage_description[0] ? med->dosage_description : "-",
           med->notes[0] ? med->notes : "-");
}

const char *medicineResultToString(MedicineResult result) {
    switch (result) {
        case MED_OK:
            return "Success";
        case MED_ERR_INVALID_ARG:
            return "Invalid medicine argument";
        case MED_ERR_DUPLICATE_ID:
            return "Duplicate medicine ID";
        case MED_ERR_INVALID_DATE:
            return "Invalid expiry date (expected YYYY-MM-DD)";
        case MED_ERR_NOT_FOUND:
            return "Medicine not found";
        case MED_ERR_ALLOC:
            return "Memory allocation failed";
        default:
            return "Unknown medicine error";
    }
}
