#include "queue.h"
#include "medicine.h"

#include <stdio.h>
#include <stdlib.h>

void initializeQueue(ReminderQueue *queue) {
    if (queue == NULL) {
        return;
    }
    queue->front = NULL;
    queue->rear = NULL;
    queue->count = 0;
}

bool isQueueEmpty(const ReminderQueue *queue) {
    return (queue == NULL || queue->front == NULL);
}

QueueResult enqueueReminder(ReminderQueue *queue, const Reminder *reminder) {
    if (queue == NULL || reminder == NULL) {
        return QUEUE_ERR_INVALID_ARG;
    }
    if (reminder->dose_id <= 0 || reminder->medicine_id <= 0) {
        return QUEUE_ERR_INVALID_ARG;
    }
    if (reminder->reminder_message[0] == '\0') {
        return QUEUE_ERR_INVALID_ARG;
    }
    if (!isValidDateTime(reminder->scheduled_time)) {
        return QUEUE_ERR_INVALID_DATETIME;
    }

    ReminderNode *node = (ReminderNode *)malloc(sizeof(ReminderNode));
    if (node == NULL) {
        return QUEUE_ERR_ALLOC;
    }

    node->data.dose_id = reminder->dose_id;
    node->data.medicine_id = reminder->medicine_id;
    copyStringSafe(node->data.reminder_message,
                   sizeof(node->data.reminder_message),
                   reminder->reminder_message);
    copyStringSafe(node->data.scheduled_time,
                   sizeof(node->data.scheduled_time),
                   reminder->scheduled_time);
    node->next = NULL;

    if (queue->rear == NULL) {
        queue->front = node;
        queue->rear = node;
    } else {
        queue->rear->next = node;
        queue->rear = node;
    }

    queue->count++;
    return QUEUE_OK;
}

QueueResult dequeueReminder(ReminderQueue *queue, Reminder *out_reminder) {
    if (queue == NULL || out_reminder == NULL) {
        return QUEUE_ERR_INVALID_ARG;
    }
    if (isQueueEmpty(queue)) {
        return QUEUE_ERR_EMPTY;
    }

    ReminderNode *front_node = queue->front;
    *out_reminder = front_node->data;

    queue->front = front_node->next;
    if (queue->front == NULL) {
        queue->rear = NULL;
    }

    free(front_node);
    queue->count--;
    return QUEUE_OK;
}

void displayPendingReminders(const ReminderQueue *queue) {
    if (isQueueEmpty(queue)) {
        printf("No pending reminders.\n");
        return;
    }

    printf("%-4s | %-7s | %-7s | %-16s | %s\n",
           "#", "Dose ID", "Med ID", "Scheduled Time", "Reminder Message");
    printf("-----+---------+---------+------------------+-----------------\n");

    const ReminderNode *curr = queue->front;
    size_t pos = 1;
    while (curr != NULL) {
        printf("%-4lu | %-7d | %-7d | %-16s | %s\n",
               (unsigned long)pos,
               curr->data.dose_id,
               curr->data.medicine_id,
               curr->data.scheduled_time,
               curr->data.reminder_message);
        curr = curr->next;
        pos++;
    }
    printf("Total pending reminders: %lu\n", (unsigned long)queue->count);
}

void freeQueue(ReminderQueue *queue) {
    if (queue == NULL) {
        return;
    }

    ReminderNode *curr = queue->front;
    while (curr != NULL) {
        ReminderNode *next = curr->next;
        free(curr);
        curr = next;
    }
    queue->front = NULL;
    queue->rear = NULL;
    queue->count = 0;
}

const char *queueResultToString(QueueResult result) {
    switch (result) {
        case QUEUE_OK:
            return "Success";
        case QUEUE_ERR_INVALID_ARG:
            return "Invalid reminder queue argument";
        case QUEUE_ERR_EMPTY:
            return "Reminder queue is empty";
        case QUEUE_ERR_INVALID_DATETIME:
            return "Invalid reminder date/time (expected YYYY-MM-DD HH:MM)";
        case QUEUE_ERR_ALLOC:
            return "Memory allocation failed";
        default:
            return "Unknown queue error";
    }
}
