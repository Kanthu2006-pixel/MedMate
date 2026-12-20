#ifndef MEDMATE_HEAP_H
#define MEDMATE_HEAP_H

#include "expiry.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum DoseStatus {
    DOSE_PENDING = 0,
    DOSE_TAKEN = 1,
    DOSE_MISSED = 2
} DoseStatus;

typedef enum HeapResult {
    HEAP_OK = 0,
    HEAP_ERR_INVALID_ARG = -1,
    HEAP_ERR_FULL = -2,
    HEAP_ERR_EMPTY = -3,
    HEAP_ERR_DUPLICATE_ID = -4,
    HEAP_ERR_INVALID_DATETIME = -5,
    HEAP_ERR_NOT_FOUND = -6,
    HEAP_ERR_ALLOC = -7
} HeapResult;

typedef struct Dose {
    int dose_id;
    int medicine_id;
    char scheduled_date_time[DATETIME_STR_MAX];
    DoseStatus status;
} Dose;

typedef struct DoseMinHeap {
    Dose *data;
    size_t size;
    size_t capacity;
} DoseMinHeap;

/* Core Min Heap operations ordered by earliest scheduled_date_time. */
HeapResult initializeHeap(DoseMinHeap *heap, size_t capacity);
void freeHeap(DoseMinHeap *heap);

bool isHeapEmpty(const DoseMinHeap *heap);
bool isHeapFull(const DoseMinHeap *heap);

void heapifyUp(DoseMinHeap *heap, size_t index);
void heapifyDown(DoseMinHeap *heap, size_t index);

HeapResult insertDose(DoseMinHeap *heap, const Dose *dose);
HeapResult peekEarliestDose(const DoseMinHeap *heap, Dose *out_dose);
HeapResult extractEarliestDose(DoseMinHeap *heap, Dose *out_dose);
void displayUpcomingDoses(const DoseMinHeap *heap);

/* Dose lookup & status update helpers. */
bool findDoseIndexInHeap(const DoseMinHeap *heap, int dose_id, size_t *out_index);
HeapResult updateDoseStatusInHeap(DoseMinHeap *heap, int dose_id, DoseStatus new_status);

const char *doseStatusToString(DoseStatus status);
const char *heapResultToString(HeapResult result);

#endif /* MEDMATE_HEAP_H */
