#ifndef MEDMATE_QUEUE_H
#define MEDMATE_QUEUE_H

#include "expiry.h"

#include <stdbool.h>
#include <stddef.h>

#define REMINDER_MSG_MAX 256

typedef enum QueueResult {
    QUEUE_OK = 0,
    QUEUE_ERR_INVALID_ARG = -1,
    QUEUE_ERR_EMPTY = -2,
    QUEUE_ERR_INVALID_DATETIME = -3,
    QUEUE_ERR_ALLOC = -4
} QueueResult;

typedef struct Reminder {
    int dose_id;
    int medicine_id;
    char reminder_message[REMINDER_MSG_MAX];
    char scheduled_time[DATETIME_STR_MAX];
} Reminder;

typedef struct ReminderNode {
    Reminder data;
    struct ReminderNode *next;
} ReminderNode;

typedef struct ReminderQueue {
    ReminderNode *front;
    ReminderNode *rear;
    size_t count;
} ReminderQueue;

/* Core FIFO Queue operations for MedMate reminders. */
void initializeQueue(ReminderQueue *queue);
QueueResult enqueueReminder(ReminderQueue *queue, const Reminder *reminder);
QueueResult dequeueReminder(ReminderQueue *queue, Reminder *out_reminder);
void displayPendingReminders(const ReminderQueue *queue);
bool isQueueEmpty(const ReminderQueue *queue);
void freeQueue(ReminderQueue *queue);

const char *queueResultToString(QueueResult result);

#endif /* MEDMATE_QUEUE_H */
