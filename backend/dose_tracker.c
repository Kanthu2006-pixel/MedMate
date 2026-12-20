#include "dose_tracker.h"
#include "medicine.h"

#include <stdio.h>
#include <stdlib.h>

void initializeDoseHistory(DoseHistoryList *history) {
    if (history == NULL) {
        return;
    }
    history->head = NULL;
    history->tail = NULL;
    history->count = 0;
}

TrackerResult recordDoseHistory(DoseHistoryList *history,
                                int dose_id,
                                int medicine_id,
                                const char *scheduled_date_time,
                                const char *recorded_date_time,
                                DoseStatus status,
                                const char *note) {
    if (history == NULL || dose_id <= 0 || medicine_id <= 0) {
        return TRACKER_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(scheduled_date_time) || !isValidDateTime(recorded_date_time)) {
        return TRACKER_ERR_INVALID_DATETIME;
    }

    DoseHistoryEntry *entry = (DoseHistoryEntry *)malloc(sizeof(DoseHistoryEntry));
    if (entry == NULL) {
        return TRACKER_ERR_ALLOC;
    }

    entry->dose_id = dose_id;
    entry->medicine_id = medicine_id;
    copyStringSafe(entry->scheduled_date_time, sizeof(entry->scheduled_date_time),
                   scheduled_date_time);
    copyStringSafe(entry->recorded_date_time, sizeof(entry->recorded_date_time),
                   recorded_date_time);
    entry->status = status;
    copyStringSafe(entry->note, sizeof(entry->note), note);
    entry->next = NULL;

    if (history->tail == NULL) {
        history->head = entry;
        history->tail = entry;
    } else {
        history->tail->next = entry;
        history->tail = entry;
    }
    history->count++;
    return TRACKER_OK;
}

void displayDoseHistory(const DoseHistoryList *history) {
    if (history == NULL || history->head == NULL) {
        printf("No dose history recorded yet.\n");
        return;
    }

    printf("%-7s | %-6s | %-16s | %-16s | %-7s | %s\n",
           "Dose ID", "Med ID", "Scheduled Time", "Recorded Time", "Status", "Note");
    printf("--------+--------+------------------+------------------+---------+-----\n");

    const DoseHistoryEntry *curr = history->head;
    while (curr != NULL) {
        printf("%-7d | %-6d | %-16s | %-16s | %-7s | %s\n",
               curr->dose_id,
               curr->medicine_id,
               curr->scheduled_date_time,
               curr->recorded_date_time,
               doseStatusToString(curr->status),
               curr->note[0] ? curr->note : "-");
        curr = curr->next;
    }
    printf("Total history records: %lu\n", (unsigned long)history->count);
}

void freeDoseHistory(DoseHistoryList *history) {
    if (history == NULL) {
        return;
    }
    DoseHistoryEntry *curr = history->head;
    while (curr != NULL) {
        DoseHistoryEntry *next = curr->next;
        free(curr);
        curr = next;
    }
    history->head = NULL;
    history->tail = NULL;
    history->count = 0;
}

TrackerResult markDoseAsTaken(DoseMinHeap *heap,
                              DoseHistoryList *history,
                              int dose_id,
                              const char *taken_date_time) {
    if (heap == NULL || dose_id <= 0) {
        return TRACKER_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(taken_date_time)) {
        return TRACKER_ERR_INVALID_DATETIME;
    }

    size_t idx = 0;
    if (!findDoseIndexInHeap(heap, dose_id, &idx)) {
        return TRACKER_ERR_NOT_FOUND;
    }

    Dose *dose = &heap->data[idx];
    if (dose->status != DOSE_PENDING) {
        return TRACKER_ERR_ALREADY_COMPLETED;
    }

    dose->status = DOSE_TAKEN;

    if (history != NULL) {
        TrackerResult hist_res = recordDoseHistory(
            history,
            dose->dose_id,
            dose->medicine_id,
            dose->scheduled_date_time,
            taken_date_time,
            DOSE_TAKEN,
            "Dose taken as scheduled."
        );
        if (hist_res != TRACKER_OK) {
            return hist_res;
        }
    }

    return TRACKER_OK;
}

bool isDoseOverdue(const Dose *dose,
                   const char *current_date_time,
                   int grace_period_minutes) {
    if (dose == NULL || grace_period_minutes < 0) {
        return false;
    }
    /* Only pending doses can become overdue. Completed/missed doses never do. */
    if (dose->status != DOSE_PENDING) {
        return false;
    }

    long long elapsed_minutes = 0;
    if (!minutesBetweenDateTimes(dose->scheduled_date_time, current_date_time, &elapsed_minutes)) {
        return false;
    }
    return elapsed_minutes > (long long)grace_period_minutes;
}

size_t detectOverdueDoses(const DoseMinHeap *heap,
                          const char *current_date_time,
                          int grace_period_minutes,
                          Dose *out_overdue,
                          size_t max_results) {
    if (heap == NULL || heap->data == NULL || out_overdue == NULL ||
        max_results == 0 || grace_period_minutes < 0) {
        return 0;
    }
    if (!isValidDateTime(current_date_time)) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < heap->size && count < max_results; i++) {
        if (isDoseOverdue(&heap->data[i], current_date_time, grace_period_minutes)) {
            out_overdue[count++] = heap->data[i];
        }
    }
    return count;
}

TrackerResult processMissedDoses(DoseMinHeap *heap,
                                 DoseHistoryList *history,
                                 const char *current_date_time,
                                 int grace_period_minutes,
                                 size_t *out_marked_count) {
    if (heap == NULL || heap->data == NULL || grace_period_minutes < 0) {
        return TRACKER_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(current_date_time)) {
        return TRACKER_ERR_INVALID_DATETIME;
    }

    size_t marked = 0;
    for (size_t i = 0; i < heap->size; i++) {
        Dose *dose = &heap->data[i];
        if (isDoseOverdue(dose, current_date_time, grace_period_minutes)) {
            dose->status = DOSE_MISSED;
            marked++;

            if (history != NULL) {
                TrackerResult hist_res = recordDoseHistory(
                    history,
                    dose->dose_id,
                    dose->medicine_id,
                    dose->scheduled_date_time,
                    current_date_time,
                    DOSE_MISSED,
                    MISSED_DOSE_ADVISORY
                );
                if (hist_res != TRACKER_OK) {
                    if (out_marked_count != NULL) {
                        *out_marked_count = marked;
                    }
                    return hist_res;
                }
            }
        }
    }

    if (out_marked_count != NULL) {
        *out_marked_count = marked;
    }
    return TRACKER_OK;
}

TrackerResult processNextReminder(ReminderQueue *queue,
                                  DoseMinHeap *heap,
                                  DoseHistoryList *history,
                                  DoseStatus outcome,
                                  const char *recorded_date_time,
                                  Reminder *out_processed) {
    if (queue == NULL || (outcome != DOSE_TAKEN && outcome != DOSE_MISSED)) {
        return TRACKER_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(recorded_date_time)) {
        return TRACKER_ERR_INVALID_DATETIME;
    }

    Reminder processed;
    QueueResult q_res = dequeueReminder(queue, &processed);
    if (q_res == QUEUE_ERR_EMPTY) {
        return TRACKER_ERR_QUEUE_EMPTY;
    }
    if (q_res != QUEUE_OK) {
        return TRACKER_ERR_INVALID_ARG;
    }

    if (out_processed != NULL) {
        *out_processed = processed;
    }

    if (heap != NULL) {
        size_t idx = 0;
        if (findDoseIndexInHeap(heap, processed.dose_id, &idx) &&
            heap->data[idx].status == DOSE_PENDING) {
            heap->data[idx].status = outcome;
        }
    }

    if (history != NULL) {
        const char *note = (outcome == DOSE_TAKEN)
                               ? "Reminder processed: dose marked taken."
                               : MISSED_DOSE_ADVISORY;
        return recordDoseHistory(history,
                                 processed.dose_id,
                                 processed.medicine_id,
                                 processed.scheduled_time,
                                 recorded_date_time,
                                 outcome,
                                 note);
    }

    return TRACKER_OK;
}

const char *trackerResultToString(TrackerResult result) {
    switch (result) {
        case TRACKER_OK:
            return "Success";
        case TRACKER_ERR_INVALID_ARG:
            return "Invalid dose tracker argument";
        case TRACKER_ERR_NOT_FOUND:
            return "Dose not found in schedule";
        case TRACKER_ERR_ALREADY_COMPLETED:
            return "Dose is already marked taken or missed";
        case TRACKER_ERR_INVALID_DATETIME:
            return "Invalid date/time (expected YYYY-MM-DD HH:MM)";
        case TRACKER_ERR_QUEUE_EMPTY:
            return "Reminder queue is empty";
        case TRACKER_ERR_ALLOC:
            return "Memory allocation failed";
        default:
            return "Unknown tracker error";
    }
}
