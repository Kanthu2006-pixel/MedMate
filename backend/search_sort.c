#include "search_sort.h"
#include "expiry.h"

static int compareMedicineByExpiry(const Medicine *a, const Medicine *b) {
    int cmp = compareDateStrings(a->expiry_date, b->expiry_date);
    if (cmp != 0) {
        return cmp;
    }
    if (a->medicine_id < b->medicine_id) {
        return -1;
    }
    if (a->medicine_id > b->medicine_id) {
        return 1;
    }
    return 0;
}

/* Array-based Insertion Sort: O(n^2) worst case, O(n) already sorted, O(1) space. */
void insertionSortMedicinesByExpiry(Medicine **arr, size_t count) {
    if (arr == NULL || count < 2) {
        return;
    }

    for (size_t i = 1; i < count; i++) {
        Medicine *key = arr[i];
        size_t j = i;
        while (j > 0 && compareMedicineByExpiry(arr[j - 1], key) > 0) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

/* In-place linked-list Insertion Sort: re-links existing nodes without extra arrays. */
void sortMedicineListByExpiry(MedicineList *list) {
    if (list == NULL || list->head == NULL || list->head->next == NULL) {
        return;
    }

    Medicine *sorted = NULL;
    Medicine *curr = list->head;

    while (curr != NULL) {
        Medicine *next = curr->next;

        if (sorted == NULL || compareMedicineByExpiry(curr, sorted) < 0) {
            curr->next = sorted;
            sorted = curr;
        } else {
            Medicine *pos = sorted;
            while (pos->next != NULL && compareMedicineByExpiry(pos->next, curr) <= 0) {
                pos = pos->next;
            }
            curr->next = pos->next;
            pos->next = curr;
        }

        curr = next;
    }

    list->head = sorted;
}

size_t getMedicinesSortedByExpiry(const MedicineList *list,
                                  Medicine **out_array,
                                  size_t max_count) {
    if (list == NULL || out_array == NULL || max_count == 0) {
        return 0;
    }

    size_t count = 0;
    Medicine *curr = list->head;
    while (curr != NULL && count < max_count) {
        out_array[count++] = curr;
        curr = curr->next;
    }

    insertionSortMedicinesByExpiry(out_array, count);
    return count;
}

Medicine *linearSearchById(const MedicineList *list, int medicine_id) {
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

Medicine *linearSearchByName(const MedicineList *list, const char *medicine_name) {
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

size_t linearSearchByNameContains(const MedicineList *list,
                                  const char *query,
                                  Medicine **out_results,
                                  size_t max_results) {
    if (list == NULL || query == NULL || query[0] == '\0' ||
        out_results == NULL || max_results == 0) {
        return 0;
    }

    size_t found = 0;
    Medicine *curr = list->head;
    while (curr != NULL && found < max_results) {
        if (containsStringIgnoreCase(curr->medicine_name, query)) {
            out_results[found++] = curr;
        }
        curr = curr->next;
    }
    return found;
}
