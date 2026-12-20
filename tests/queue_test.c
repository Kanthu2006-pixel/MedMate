#include "queue.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void testEmptyQueueBehavior(void) {
    ReminderQueue queue;
    initializeQueue(&queue);

    assert(isQueueEmpty(&queue));
    assert(queue.count == 0);

    Reminder out;
    assert(dequeueReminder(&queue, &out) == QUEUE_ERR_EMPTY);

    displayPendingReminders(&queue);
    freeQueue(&queue);
    printf("[PASS] queue: empty queue behavior\n");
}

static void testFifoOrderAndRefill(void) {
    ReminderQueue queue;
    initializeQueue(&queue);

    Reminder r1 = {1, 101, "First reminder", "2026-12-19 08:00"};
    Reminder r2 = {2, 102, "Second reminder", "2026-12-19 09:00"};
    Reminder r3 = {3, 103, "Third reminder", "2026-12-19 10:00"};

    assert(enqueueReminder(&queue, &r1) == QUEUE_OK);
    assert(enqueueReminder(&queue, &r2) == QUEUE_OK);
    assert(enqueueReminder(&queue, &r3) == QUEUE_OK);
    assert(queue.count == 3);
    assert(!isQueueEmpty(&queue));

    displayPendingReminders(&queue);

    Reminder out;
    assert(dequeueReminder(&queue, &out) == QUEUE_OK);
    assert(out.dose_id == 1 && strcmp(out.reminder_message, "First reminder") == 0);

    assert(dequeueReminder(&queue, &out) == QUEUE_OK);
    assert(out.dose_id == 2 && strcmp(out.reminder_message, "Second reminder") == 0);

    assert(dequeueReminder(&queue, &out) == QUEUE_OK);
    assert(out.dose_id == 3 && strcmp(out.reminder_message, "Third reminder") == 0);

    assert(isQueueEmpty(&queue));
    assert(queue.front == NULL && queue.rear == NULL && queue.count == 0);
    assert(dequeueReminder(&queue, &out) == QUEUE_ERR_EMPTY);

    /* Enqueue again after draining to verify rear pointer reset */
    Reminder r4 = {4, 104, "Fourth reminder", "2026-12-19 12:00"};
    assert(enqueueReminder(&queue, &r4) == QUEUE_OK);
    assert(queue.count == 1);
    assert(dequeueReminder(&queue, &out) == QUEUE_OK);
    assert(out.dose_id == 4);

    freeQueue(&queue);
    printf("[PASS] queue: strict FIFO order and drain/refill\n");
}

static void testQueueValidation(void) {
    ReminderQueue queue;
    initializeQueue(&queue);

    Reminder bad_dt = {1, 101, "Bad time", "2026-12-19 25:00"};
    Reminder empty_msg = {1, 101, "", "2026-12-19 10:00"};
    Reminder bad_id = {0, 101, "Zero ID", "2026-12-19 10:00"};

    assert(enqueueReminder(&queue, &bad_dt) == QUEUE_ERR_INVALID_DATETIME);
    assert(enqueueReminder(&queue, &empty_msg) == QUEUE_ERR_INVALID_ARG);
    assert(enqueueReminder(&queue, &bad_id) == QUEUE_ERR_INVALID_ARG);
    assert(isQueueEmpty(&queue));

    freeQueue(&queue);
    printf("[PASS] queue: validation checks\n");
}

int main(void) {
    testEmptyQueueBehavior();
    testFifoOrderAndRefill();
    testQueueValidation();
    printf("All queue_test checks passed.\n");
    return 0;
}
