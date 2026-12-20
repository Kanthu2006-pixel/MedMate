#ifndef MEDMATE_SEARCH_SORT_H
#define MEDMATE_SEARCH_SORT_H

#include "linked_list.h"

#include <stddef.h>

/* Genuine Insertion Sort implementations (no qsort/built-in sort).
 * Medicines are ordered by nearest expiry date first; ties break by medicine_id.
 */
void insertionSortMedicinesByExpiry(Medicine **arr, size_t count);
void sortMedicineListByExpiry(MedicineList *list);

/* Non-destructive helper: copies pointers from list into out_array and sorts
 * them with insertionSortMedicinesByExpiry().
 */
size_t getMedicinesSortedByExpiry(const MedicineList *list,
                                  Medicine **out_array,
                                  size_t max_count);

/* Genuine Linear Search implementations over the medicine linked list. */
Medicine *linearSearchById(const MedicineList *list, int medicine_id);
Medicine *linearSearchByName(const MedicineList *list, const char *medicine_name);
size_t linearSearchByNameContains(const MedicineList *list,
                                  const char *query,
                                  Medicine **out_results,
                                  size_t max_results);

#endif /* MEDMATE_SEARCH_SORT_H */
