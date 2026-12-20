#ifndef MEDMATE_DOSE_TRACKER_H
#define MEDMATE_DOSE_TRACKER_H

#include "heap.h"
#include "queue.h"

#include <stdbool.h>
#include <stddef.h>

#define DEFAULT_MISSED_GRACE_MINUTES 60
#define MISSED_DOSE_ADVISORY \
    "Do not take an extra or double dose. Follow your prescribed instructions or consult a healthcare professional."

typedef enum TrackerResult {
    TRACKER_OK = 0,
    TRACKER_ERR_INVALID_ARG = -1,
    TRACKER_ERR_NOT_FOUND = -2,
    TRACKER_ERR_ALREADY_COMPLETED = -3,
    TRACKER_ERR_INVALID_DATETIME = -4,
    TRACKER_ERR_QUEUE_EMPTY = -5,
    TRACKER_ERR_ALLOC = -6
} TrackerResult;

typedef struct DoseHistoryEntry {
    int dose_id;
    int medicine_id;
    char scheduled_date_time[DATETIME_STR_MAX];
    char recorded_date_time[DATETIME_STR_MAX];
    DoseStatus status;
    char note[REMINDER_MSG_MAX];
    struct DoseHistoryEntry *next;
} DoseHistoryEntry;

typedef struct DoseHistoryList {
    DoseHistoryEntry *head;
    DoseHistoryEntry *tail;
    size_t count;
} DoseHistoryList;

/* History linked-list management. */
void initializeDoseHistory(DoseHistoryList *history);
TrackerResult recordDoseHistory(DoseHistoryList *history,
                                int dose_id,
                                int medicine_id,
                                const char *scheduled_date_time,
                                const char *recorded_date_time,
                                DoseStatus status,
                                const char *note);
void displayDoseHistory(const DoseHistoryList *history);
void freeDoseHistory(DoseHistoryList *history);

/* Dose status transitions and overdue/missed detection. */
TrackerResult markDoseAsTaken(DoseMinHeap *heap,
                              DoseHistoryList *history,
                              int dose_id,
                              const char *taken_date_time);

bool isDoseOverdue(const Dose *dose,
                   const char *current_date_time,
                   int grace_period_minutes);

size_t detectOverdueDoses(const DoseMinHeap *heap,
                          const char *current_date_time,
                          int grace_period_minutes,
                          Dose *out_overdue,
                          size_t max_results);

TrackerResult processMissedDoses(DoseMinHeap *heap,
                                 DoseHistoryList *history,
                                 const char *current_date_time,
                                 int grace_period_minutes,
                                 size_t *out_marked_count);

/* Dequeue next FIFO reminder, update heap status if pending, and log to history. */
TrackerResult processNextReminder(ReminderQueue *queue,
                                  DoseMinHeap *heap,
                                  DoseHistoryList *history,
                                  DoseStatus outcome,
                                  const char *recorded_date_time,
                                  Reminder *out_processed);

const char *trackerResultToString(TrackerResult result);

#endif /* MEDMATE_DOSE_TRACKER_H */
