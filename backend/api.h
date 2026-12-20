#ifndef MEDMATE_API_H
#define MEDMATE_API_H

#include "auth.h"
#include "database.h"
#include "dose_tracker.h"
#include "expiry.h"
#include "heap.h"
#include "linked_list.h"
#include "queue.h"

#include <stdbool.h>
#include <stddef.h>

/* Application state holding persistent SQLite connection and live C DSA structures
 * scoped to the currently authenticated user_id.
 */
typedef struct MedMateApp {
    MedMateDB db;
    int active_user_id;
    MedicineList medicines;       /* Singly Linked List */
    DoseMinHeap pending_doses;    /* Binary Min Heap (Pending doses only) */
    ReminderQueue reminders;      /* FIFO Queue rebuilt from pending_doses */
    DoseHistoryList history;      /* Singly Linked List (audit trail) */
    int near_expiry_days;
    int missed_grace_minutes;
} MedMateApp;

/* HTTP request/response abstraction decoupled from Winsock sockets for testing. */
typedef struct HttpRequest {
    const char *method;
    const char *path;
    const char *query;
    const char *body;
    const char *auth_token;       /* From Authorization: Bearer or medmate_session cookie */
} HttpRequest;

typedef struct HttpResponse {
    int status_code;
    char content_type[64];
    char set_cookie[256];         /* Optional Set-Cookie header value */
    char *body;
    size_t body_len;
} HttpResponse;

/* Application lifecycle & SQLite <-> DSA synchronization. */
DbResult appInit(MedMateApp *app, const char *db_path, size_t initial_heap_capacity);
DbResult appReloadFromDb(MedMateApp *app);
DbResult appSyncUserContext(MedMateApp *app, int user_id);
void appRebuildReminders(MedMateApp *app);
void appFree(MedMateApp *app);

/* Refreshes overdue Pending doses atomically in SQLite + in-memory DSA structures. */
DbResult appRefreshMissedDoses(MedMateApp *app,
                               const char *current_date_time,
                               size_t *out_marked_count);

/* Dispatches an HTTP request against app and allocates resp->body (caller calls httpResponseFree). */
void apiDispatch(MedMateApp *app, const HttpRequest *req, HttpResponse *resp);
void httpResponseFree(HttpResponse *resp);

#endif /* MEDMATE_API_H */
