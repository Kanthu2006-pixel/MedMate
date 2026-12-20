#include "heap.h"
#include "medicine.h"

#include <stdio.h>
#include <stdlib.h>

static int compareDoses(const Dose *a, const Dose *b) {
    int cmp = compareDateTimeStrings(a->scheduled_date_time, b->scheduled_date_time);
    if (cmp != 0) {
        return cmp;
    }
    if (a->dose_id < b->dose_id) {
        return -1;
    }
    if (a->dose_id > b->dose_id) {
        return 1;
    }
    return 0;
}

static void swapDoses(Dose *a, Dose *b) {
    Dose temp = *a;
    *a = *b;
    *b = temp;
}

HeapResult initializeHeap(DoseMinHeap *heap, size_t capacity) {
    if (heap == NULL || capacity == 0) {
        return HEAP_ERR_INVALID_ARG;
    }

    heap->data = (Dose *)malloc(sizeof(Dose) * capacity);
    if (heap->data == NULL) {
        heap->size = 0;
        heap->capacity = 0;
        return HEAP_ERR_ALLOC;
    }

    heap->size = 0;
    heap->capacity = capacity;
    return HEAP_OK;
}

void freeHeap(DoseMinHeap *heap) {
    if (heap == NULL) {
        return;
    }
    free(heap->data);
    heap->data = NULL;
    heap->size = 0;
    heap->capacity = 0;
}

bool isHeapEmpty(const DoseMinHeap *heap) {
    return (heap == NULL || heap->data == NULL || heap->size == 0);
}

bool isHeapFull(const DoseMinHeap *heap) {
    return (heap == NULL || heap->data == NULL || heap->size >= heap->capacity);
}

void heapifyUp(DoseMinHeap *heap, size_t index) {
    if (heap == NULL || heap->data == NULL || index >= heap->size) {
        return;
    }

    while (index > 0) {
        size_t parent = (index - 1) / 2;
        if (compareDoses(&heap->data[index], &heap->data[parent]) < 0) {
            swapDoses(&heap->data[index], &heap->data[parent]);
            index = parent;
        } else {
            break;
        }
    }
}

void heapifyDown(DoseMinHeap *heap, size_t index) {
    if (heap == NULL || heap->data == NULL || index >= heap->size) {
        return;
    }

    while (true) {
        size_t left = 2 * index + 1;
        size_t right = 2 * index + 2;
        size_t smallest = index;

        if (left < heap->size && compareDoses(&heap->data[left], &heap->data[smallest]) < 0) {
            smallest = left;
        }
        if (right < heap->size && compareDoses(&heap->data[right], &heap->data[smallest]) < 0) {
            smallest = right;
        }

        if (smallest != index) {
            swapDoses(&heap->data[index], &heap->data[smallest]);
            index = smallest;
        } else {
            break;
        }
    }
}

bool findDoseIndexInHeap(const DoseMinHeap *heap, int dose_id, size_t *out_index) {
    if (heap == NULL || heap->data == NULL || dose_id <= 0) {
        return false;
    }
    for (size_t i = 0; i < heap->size; i++) {
        if (heap->data[i].dose_id == dose_id) {
            if (out_index != NULL) {
                *out_index = i;
            }
            return true;
        }
    }
    return false;
}

HeapResult insertDose(DoseMinHeap *heap, const Dose *dose) {
    if (heap == NULL || heap->data == NULL || dose == NULL) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (dose->dose_id <= 0 || dose->medicine_id <= 0) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (dose->status != DOSE_PENDING &&
        dose->status != DOSE_TAKEN &&
        dose->status != DOSE_MISSED) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(dose->scheduled_date_time)) {
        return HEAP_ERR_INVALID_DATETIME;
    }
    if (isHeapFull(heap)) {
        return HEAP_ERR_FULL;
    }
    if (findDoseIndexInHeap(heap, dose->dose_id, NULL)) {
        return HEAP_ERR_DUPLICATE_ID;
    }

    Dose copy = *dose;
    copyStringSafe(copy.scheduled_date_time, sizeof(copy.scheduled_date_time),
                   dose->scheduled_date_time);

    heap->data[heap->size] = copy;
    heap->size++;
    heapifyUp(heap, heap->size - 1);
    return HEAP_OK;
}

HeapResult peekEarliestDose(const DoseMinHeap *heap, Dose *out_dose) {
    if (heap == NULL || out_dose == NULL) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (isHeapEmpty(heap)) {
        return HEAP_ERR_EMPTY;
    }
    *out_dose = heap->data[0];
    return HEAP_OK;
}

HeapResult extractEarliestDose(DoseMinHeap *heap, Dose *out_dose) {
    if (heap == NULL || out_dose == NULL) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (isHeapEmpty(heap)) {
        return HEAP_ERR_EMPTY;
    }

    *out_dose = heap->data[0];
    heap->size--;
    if (heap->size > 0) {
        heap->data[0] = heap->data[heap->size];
        heapifyDown(heap, 0);
    }
    return HEAP_OK;
}

void displayUpcomingDoses(const DoseMinHeap *heap) {
    if (isHeapEmpty(heap)) {
        printf("No scheduled doses.\n");
        return;
    }

    /* Clone the heap so displaying in chronological order is non-destructive. */
    DoseMinHeap temp;
    if (initializeHeap(&temp, heap->size) != HEAP_OK) {
        printf("Unable to allocate temporary buffer to display doses.\n");
        return;
    }
    for (size_t i = 0; i < heap->size; i++) {
        temp.data[i] = heap->data[i];
    }
    temp.size = heap->size;

    printf("%-7s | %-7s | %-16s | %-8s\n",
           "Dose ID", "Med ID", "Scheduled Time", "Status");
    printf("--------+---------+------------------+---------\n");

    Dose current;
    while (extractEarliestDose(&temp, &current) == HEAP_OK) {
        printf("%-7d | %-7d | %-16s | %-8s\n",
               current.dose_id,
               current.medicine_id,
               current.scheduled_date_time,
               doseStatusToString(current.status));
    }

    printf("Total scheduled doses: %lu\n", (unsigned long)heap->size);
    freeHeap(&temp);
}

HeapResult updateDoseStatusInHeap(DoseMinHeap *heap, int dose_id, DoseStatus new_status) {
    if (heap == NULL || heap->data == NULL || dose_id <= 0) {
        return HEAP_ERR_INVALID_ARG;
    }
    if (new_status != DOSE_PENDING &&
        new_status != DOSE_TAKEN &&
        new_status != DOSE_MISSED) {
        return HEAP_ERR_INVALID_ARG;
    }

    size_t idx = 0;
    if (!findDoseIndexInHeap(heap, dose_id, &idx)) {
        return HEAP_ERR_NOT_FOUND;
    }
    heap->data[idx].status = new_status;
    return HEAP_OK;
}

const char *doseStatusToString(DoseStatus status) {
    switch (status) {
        case DOSE_PENDING:
            return "Pending";
        case DOSE_TAKEN:
            return "Taken";
        case DOSE_MISSED:
            return "Missed";
        default:
            return "Unknown";
    }
}

const char *heapResultToString(HeapResult result) {
    switch (result) {
        case HEAP_OK:
            return "Success";
        case HEAP_ERR_INVALID_ARG:
            return "Invalid dose heap argument";
        case HEAP_ERR_FULL:
            return "Dose heap is full";
        case HEAP_ERR_EMPTY:
            return "Dose heap is empty";
        case HEAP_ERR_DUPLICATE_ID:
            return "Duplicate dose ID";
        case HEAP_ERR_INVALID_DATETIME:
            return "Invalid date/time (expected YYYY-MM-DD HH:MM)";
        case HEAP_ERR_NOT_FOUND:
            return "Dose not found";
        case HEAP_ERR_ALLOC:
            return "Memory allocation failed";
        default:
            return "Unknown heap error";
    }
}
