#include "api.h"
#include "json_utils.h"
#include "search_sort.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------- Response Helpers ---------------- */

static void setJsonResponse(HttpResponse *resp, int status_code, JsonBuf *buf) {
    resp->status_code = status_code;
    copyStringSafe(resp->content_type, sizeof(resp->content_type), "application/json");
    if (buf == NULL || buf->error || buf->data == NULL) {
        if (buf != NULL) {
            jsonBufFree(buf);
        }
        const char *fallback = "{\"error\":\"Internal memory error\",\"code\":500}";
        resp->status_code = 500;
        resp->body = (char *)malloc(strlen(fallback) + 1);
        if (resp->body != NULL) {
            strcpy(resp->body, fallback);
            resp->body_len = strlen(fallback);
        } else {
            resp->body_len = 0;
        }
        return;
    }
    resp->body = buf->data;
    resp->body_len = buf->len;
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

static void sendError(HttpResponse *resp, int status_code, const char *message) {
    JsonBuf buf;
    if (!jsonBufInit(&buf, 128)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "error", message ? message : "Request failed");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "code", status_code);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, status_code, &buf);
}

void httpResponseFree(HttpResponse *resp) {
    if (resp == NULL) {
        return;
    }
    free(resp->body);
    resp->body = NULL;
    resp->body_len = 0;
}

/* ---------------- Path / Query / Time Helpers ---------------- */

static bool parsePositiveIntStrict(const char *str, int *out_val) {
    if (str == NULL || str[0] == '\0' || out_val == NULL) {
        return false;
    }
    for (const char *p = str; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }
    errno = 0;
    char *endptr = NULL;
    long val = strtol(str, &endptr, 10);
    if (errno == ERANGE || endptr == NULL || *endptr != '\0' || val <= 0 || val > INT_MAX) {
        return false;
    }
    *out_val = (int)val;
    return true;
}

static bool parseNonNegativeIntStrict(const char *str, int *out_val) {
    if (str == NULL || str[0] == '\0' || out_val == NULL) {
        return false;
    }
    for (const char *p = str; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }
    errno = 0;
    char *endptr = NULL;
    long val = strtol(str, &endptr, 10);
    if (errno == ERANGE || endptr == NULL || *endptr != '\0' || val < 0 || val > INT_MAX) {
        return false;
    }
    *out_val = (int)val;
    return true;
}

static void getCurrentTimestamp(char *out_buf, size_t buf_size) {
    if (out_buf == NULL || buf_size < AUTH_CREATED_AT_MAX) {
        return;
    }
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (local == NULL) {
        copyStringSafe(out_buf, buf_size, "1970-01-01 00:00:00");
        return;
    }
    snprintf(out_buf, buf_size, "%04d-%02d-%02d %02d:%02d:%02d",
             local->tm_year + 1900, local->tm_mon + 1, local->tm_mday,
             local->tm_hour, local->tm_min, local->tm_sec);
}

static void urlDecode(const char *src, char *dest, size_t dest_size) {
    if (dest == NULL || dest_size == 0) {
        return;
    }
    dest[0] = '\0';
    if (src == NULL) {
        return;
    }
    size_t di = 0;
    for (size_t si = 0; src[si] != '\0' && di + 1 < dest_size; si++) {
        if (src[si] == '+') {
            dest[di++] = ' ';
        } else if (src[si] == '%' &&
                   isxdigit((unsigned char)src[si + 1]) &&
                   isxdigit((unsigned char)src[si + 2])) {
            char hex[3] = {src[si + 1], src[si + 2], '\0'};
            dest[di++] = (char)strtol(hex, NULL, 16);
            si += 2;
        } else {
            dest[di++] = src[si];
        }
    }
    dest[di] = '\0';
}

static bool getQueryParam(const char *query, const char *key, char *out_buf, size_t out_size) {
    if (query == NULL || query[0] == '\0' || key == NULL || out_buf == NULL || out_size == 0) {
        return false;
    }
    size_t key_len = strlen(key);
    const char *p = query;
    while (*p != '\0') {
        const char *amp = strchr(p, '&');
        size_t pair_len = (amp != NULL) ? (size_t)(amp - p) : strlen(p);
        if (pair_len > key_len && strncmp(p, key, key_len) == 0 && p[key_len] == '=') {
            char encoded[256];
            size_t val_len = pair_len - key_len - 1;
            if (val_len >= sizeof(encoded)) {
                val_len = sizeof(encoded) - 1;
            }
            memcpy(encoded, p + key_len + 1, val_len);
            encoded[val_len] = '\0';
            urlDecode(encoded, out_buf, out_size);
            return true;
        }
        if (amp == NULL) {
            break;
        }
        p = amp + 1;
    }
    return false;
}

static bool extractPathId(const char *path, const char *prefix, const char *suffix, int *out_id) {
    size_t plen = strlen(prefix);
    size_t slen = (suffix != NULL) ? strlen(suffix) : 0;
    size_t total = strlen(path);

    if (total <= plen + slen || strncmp(path, prefix, plen) != 0) {
        return false;
    }
    if (slen > 0 && strcmp(path + total - slen, suffix) != 0) {
        return false;
    }
    size_t id_len = total - plen - slen;
    if (id_len == 0 || id_len >= 16) {
        return false;
    }
    char id_buf[16];
    memcpy(id_buf, path + plen, id_len);
    id_buf[id_len] = '\0';
    return parsePositiveIntStrict(id_buf, out_id);
}

static int mapDbStatusToHttp(DbResult res) {
    switch (res) {
        case DB_ERR_INVALID_ARG:
            return 400;
        case DB_ERR_NOT_FOUND:
        case DB_ERR_FOREIGN_KEY:
            return 404;
        case DB_ERR_CONFLICT:
            return 409;
        default:
            return 500;
    }
}

/* ---------------- JSON Serializers ---------------- */

/* Never include password_hash or password_salt in API responses! */
static void appendPublicUserJson(JsonBuf *buf, const User *user) {
    jsonBufAppendChar(buf, '{');
    jsonBufAppendKeyInt(buf, "user_id", user->user_id);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "full_name", user->full_name);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "email", user->email);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "created_at", user->created_at);
    jsonBufAppendChar(buf, '}');
}

static void appendMedicineJson(JsonBuf *buf, const Medicine *med, const char *ref_date, int threshold_days) {
    int days_remaining = 0;
    daysBetweenDates(ref_date, med->expiry_date, &days_remaining);
    ExpiryStatus status = classifyExpiry(med->expiry_date, ref_date, threshold_days);

    jsonBufAppendChar(buf, '{');
    jsonBufAppendKeyInt(buf, "medicine_id", med->medicine_id);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "medicine_name", med->medicine_name);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyInt(buf, "quantity", med->quantity);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "expiry_date", med->expiry_date);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "dosage_description", med->dosage_description);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "notes", med->notes);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyInt(buf, "days_until_expiry", days_remaining);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "expiry_status", expiryStatusToString(status));
    jsonBufAppendChar(buf, '}');
}

static void appendDoseJson(JsonBuf *buf, const MedicineList *medicines, const Dose *dose) {
    const Medicine *med = linearSearchById(medicines, dose->medicine_id);
    const char *med_name = (med != NULL) ? med->medicine_name : "";
    const char *dosage = (med != NULL) ? med->dosage_description : "";

    jsonBufAppendChar(buf, '{');
    jsonBufAppendKeyInt(buf, "dose_id", dose->dose_id);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyInt(buf, "medicine_id", dose->medicine_id);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "medicine_name", med_name);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "dosage_description", dosage);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "scheduled_date_time", dose->scheduled_date_time);
    jsonBufAppendChar(buf, ',');
    jsonBufAppendKeyString(buf, "status", doseStatusToString(dose->status));
    if (dose->status == DOSE_MISSED) {
        jsonBufAppendChar(buf, ',');
        jsonBufAppendKeyString(buf, "safety_advisory", MISSED_DOSE_ADVISORY);
    }
    jsonBufAppendChar(buf, '}');
}

/* ---------------- App Lifecycle & Per-User Sync ---------------- */

void appRebuildReminders(MedMateApp *app) {
    if (app == NULL) {
        return;
    }
    freeQueue(&app->reminders);
    initializeQueue(&app->reminders);

    if (isHeapEmpty(&app->pending_doses)) {
        return;
    }

    DoseMinHeap temp;
    if (initializeHeap(&temp, app->pending_doses.size) != HEAP_OK) {
        return;
    }
    for (size_t i = 0; i < app->pending_doses.size; i++) {
        temp.data[i] = app->pending_doses.data[i];
    }
    temp.size = app->pending_doses.size;

    Dose current;
    while (extractEarliestDose(&temp, &current) == HEAP_OK) {
        if (current.status != DOSE_PENDING) {
            continue;
        }
        const Medicine *med = linearSearchById(&app->medicines, current.medicine_id);
        Reminder rem;
        rem.dose_id = current.dose_id;
        rem.medicine_id = current.medicine_id;
        copyStringSafe(rem.scheduled_time, sizeof(rem.scheduled_time), current.scheduled_date_time);

        if (med != NULL && med->dosage_description[0] != '\0') {
            snprintf(rem.reminder_message, sizeof(rem.reminder_message),
                     "Take %s (%s)", med->medicine_name, med->dosage_description);
        } else if (med != NULL) {
            snprintf(rem.reminder_message, sizeof(rem.reminder_message),
                     "Take %s", med->medicine_name);
        } else {
            snprintf(rem.reminder_message, sizeof(rem.reminder_message),
                     "Take scheduled medicine #%d", current.medicine_id);
        }
        enqueueReminder(&app->reminders, &rem);
    }

    freeHeap(&temp);
}

DbResult appSyncUserContext(MedMateApp *app, int user_id) {
    if (app == NULL || !app->db.is_open || user_id < 0) {
        return DB_ERR_INVALID_ARG;
    }

    DbResult res = dbLoadMedicinesForUser(&app->db, user_id, &app->medicines);
    if (res != DB_OK) {
        return res;
    }

    res = dbLoadPendingDosesForUser(&app->db, user_id, &app->pending_doses);
    if (res != DB_OK) {
        return res;
    }

    res = dbLoadDoseHistoryForUser(&app->db, user_id, &app->history);
    if (res != DB_OK) {
        return res;
    }

    app->active_user_id = user_id;
    appRebuildReminders(app);
    return DB_OK;
}

DbResult appReloadFromDb(MedMateApp *app) {
    if (app == NULL) {
        return DB_ERR_INVALID_ARG;
    }
    return appSyncUserContext(app, app->active_user_id);
}

DbResult appInit(MedMateApp *app, const char *db_path, size_t initial_heap_capacity) {
    if (app == NULL || db_path == NULL || db_path[0] == '\0') {
        return DB_ERR_INVALID_ARG;
    }
    memset(app, 0, sizeof(*app));
    app->active_user_id = 0;
    app->near_expiry_days = DEFAULT_NEAR_EXPIRY_DAYS;
    app->missed_grace_minutes = DEFAULT_MISSED_GRACE_MINUTES;

    initializeMedicineList(&app->medicines);
    initializeQueue(&app->reminders);
    initializeDoseHistory(&app->history);
    if (initializeHeap(&app->pending_doses,
                       initial_heap_capacity > 0 ? initial_heap_capacity : 64) != HEAP_OK) {
        return DB_ERR_ALLOC;
    }

    DbResult res = dbOpen(&app->db, db_path);
    if (res != DB_OK) {
        appFree(app);
        return res;
    }

    res = dbInitializeSchema(&app->db);
    if (res != DB_OK) {
        appFree(app);
        return res;
    }

    /* Purge any stale expired sessions on startup. */
    (void)dbDeleteExpiredSessions(&app->db, (long long)time(NULL));
    return DB_OK;
}

void appFree(MedMateApp *app) {
    if (app == NULL) {
        return;
    }
    freeMedicineList(&app->medicines);
    freeHeap(&app->pending_doses);
    freeQueue(&app->reminders);
    freeDoseHistory(&app->history);
    dbClose(&app->db);
}

DbResult appRefreshMissedDoses(MedMateApp *app,
                               const char *current_date_time,
                               size_t *out_marked_count) {
    if (app == NULL || !isValidDateTime(current_date_time)) {
        return DB_ERR_INVALID_ARG;
    }
    if (out_marked_count != NULL) {
        *out_marked_count = 0;
    }
    if (isHeapEmpty(&app->pending_doses)) {
        return DB_OK;
    }

    Dose *overdue = (Dose *)malloc(sizeof(Dose) * app->pending_doses.size);
    if (overdue == NULL) {
        return DB_ERR_ALLOC;
    }
    size_t count = detectOverdueDoses(&app->pending_doses,
                                      current_date_time,
                                      app->missed_grace_minutes,
                                      overdue,
                                      app->pending_doses.size);
    if (count == 0) {
        free(overdue);
        return DB_OK;
    }

    DbResult res = dbBeginTransaction(&app->db);
    if (res != DB_OK) {
        free(overdue);
        return res;
    }

    for (size_t i = 0; i < count; i++) {
        res = dbUpdateDoseStatusForUser(&app->db, app->active_user_id, overdue[i].dose_id, DOSE_MISSED);
        if (res != DB_OK) {
            dbRollbackTransaction(&app->db);
            free(overdue);
            return res;
        }

        DoseHistoryEntry entry;
        entry.dose_id = overdue[i].dose_id;
        entry.medicine_id = overdue[i].medicine_id;
        copyStringSafe(entry.scheduled_date_time, sizeof(entry.scheduled_date_time),
                       overdue[i].scheduled_date_time);
        copyStringSafe(entry.recorded_date_time, sizeof(entry.recorded_date_time),
                       current_date_time);
        entry.status = DOSE_MISSED;
        copyStringSafe(entry.note, sizeof(entry.note), MISSED_DOSE_ADVISORY);
        entry.next = NULL;

        res = dbInsertDoseHistoryForUser(&app->db, app->active_user_id, &entry);
        if (res != DB_OK) {
            dbRollbackTransaction(&app->db);
            free(overdue);
            return res;
        }
    }

    res = dbCommitTransaction(&app->db);
    free(overdue);
    if (res != DB_OK) {
        dbRollbackTransaction(&app->db);
        return res;
    }

    dbLoadPendingDosesForUser(&app->db, app->active_user_id, &app->pending_doses);
    dbLoadDoseHistoryForUser(&app->db, app->active_user_id, &app->history);
    appRebuildReminders(app);

    if (out_marked_count != NULL) {
        *out_marked_count = count;
    }
    return DB_OK;
}

/* ---------------- Session Authentication Guard ---------------- */

static bool authenticateRequest(MedMateApp *app, const HttpRequest *req, User *out_user) {
    if (app == NULL || req == NULL || out_user == NULL) {
        return false;
    }
    if (req->auth_token == NULL || req->auth_token[0] == '\0') {
        return false;
    }

    char token_hash[AUTH_HASH_HEX_MAX];
    if (!authHashSessionToken(req->auth_token, token_hash, sizeof(token_hash))) {
        return false;
    }

    long long now_epoch = (long long)time(NULL);
    DbResult res = dbGetSessionUser(&app->db, token_hash, now_epoch, out_user);
    return (res == DB_OK && out_user->user_id > 0);
}

/* ---------------- Auth Handlers ---------------- */

static void handleAuthRegister(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    if (!authCryptoAvailable()) {
        sendError(resp, 500, "Secure password service is unavailable");
        return;
    }

    JsonObject obj;
    char parse_err[128] = {0};
    if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
        sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
        return;
    }

    char full_name[AUTH_FULL_NAME_MAX] = {0};
    char raw_email[AUTH_EMAIL_MAX] = {0};
    char password[AUTH_PASSWORD_MAX + 2] = {0};
    char confirm_password[AUTH_PASSWORD_MAX + 2] = {0};
    bool has_name = false, has_email = false, has_pw = false, has_confirm = false;

    bool types_ok =
        jsonGetString(&obj, "full_name", full_name, sizeof(full_name), &has_name) &&
        jsonGetString(&obj, "email", raw_email, sizeof(raw_email), &has_email) &&
        jsonGetString(&obj, "password", password, sizeof(password), &has_pw) &&
        jsonGetString(&obj, "confirm_password", confirm_password, sizeof(confirm_password), &has_confirm);
    jsonFreeObject(&obj);

    if (!types_ok) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, "Invalid field type in registration request");
        return;
    }

    if (!has_name || !has_email || !has_pw) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, "Required fields: full_name, email, password");
        return;
    }

    if (!authIsValidFullName(full_name)) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, "Full name must be at least 2 characters.");
        return;
    }

    char email[AUTH_EMAIL_MAX] = {0};
    authNormalizeEmail(raw_email, email, sizeof(email));
    if (!authIsValidEmail(email)) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, "Please enter a valid email address.");
        return;
    }

    const char *pw_err = NULL;
    if (!authIsValidPassword(password, &pw_err)) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, pw_err ? pw_err : "Invalid password.");
        return;
    }

    if (has_confirm && strcmp(password, confirm_password) != 0) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 400, "Passwords do not match.");
        return;
    }

    User user;
    memset(&user, 0, sizeof(user));
    copyStringSafe(user.full_name, sizeof(user.full_name), full_name);
    copyStringSafe(user.email, sizeof(user.email), email);
    getCurrentTimestamp(user.created_at, sizeof(user.created_at));

    if (!authGenerateSaltHex(user.password_salt, sizeof(user.password_salt)) ||
        !authHashPassword(password, user.password_salt, user.password_hash, sizeof(user.password_hash))) {
        memset(password, 0, sizeof(password));
        memset(confirm_password, 0, sizeof(confirm_password));
        sendError(resp, 500, "Failed to securely hash password");
        return;
    }

    memset(password, 0, sizeof(password));
    memset(confirm_password, 0, sizeof(confirm_password));

    DbResult db_res = dbCreateUser(&app->db, &user);
    if (db_res != DB_OK) {
        memset(user.password_hash, 0, sizeof(user.password_hash));
        memset(user.password_salt, 0, sizeof(user.password_salt));
        if (db_res == DB_ERR_CONFLICT) {
            sendError(resp, 409, "An account with this email address already exists.");
        } else {
            sendError(resp, 500, "Failed to create account.");
        }
        return;
    }

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        memset(user.password_hash, 0, sizeof(user.password_hash));
        memset(user.password_salt, 0, sizeof(user.password_salt));
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "message", "Account created successfully.");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKey(&buf, "user");
    appendPublicUserJson(&buf, &user);
    jsonBufAppendChar(&buf, '}');

    memset(user.password_hash, 0, sizeof(user.password_hash));
    memset(user.password_salt, 0, sizeof(user.password_salt));
    setJsonResponse(resp, 201, &buf);
}

static void handleAuthLogin(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    if (!authCryptoAvailable()) {
        sendError(resp, 500, "Secure authentication service is unavailable");
        return;
    }

    JsonObject obj;
    char parse_err[128] = {0};
    if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
        sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
        return;
    }

    char raw_email[AUTH_EMAIL_MAX] = {0};
    char password[AUTH_PASSWORD_MAX + 2] = {0};
    bool has_email = false, has_pw = false;

    bool types_ok =
        jsonGetString(&obj, "email", raw_email, sizeof(raw_email), &has_email) &&
        jsonGetString(&obj, "password", password, sizeof(password), &has_pw);
    jsonFreeObject(&obj);

    if (!types_ok || !has_email || !has_pw || raw_email[0] == '\0' || password[0] == '\0') {
        memset(password, 0, sizeof(password));
        sendError(resp, 400, "Email address and password are required.");
        return;
    }

    char email[AUTH_EMAIL_MAX] = {0};
    authNormalizeEmail(raw_email, email, sizeof(email));

    User user;
    memset(&user, 0, sizeof(user));
    DbResult db_res = dbGetUserByEmail(&app->db, email, &user);
    bool valid = (db_res == DB_OK) &&
                 authVerifyPassword(password, user.password_salt, user.password_hash);
    memset(password, 0, sizeof(password));

    if (!valid) {
        memset(&user, 0, sizeof(user));
        sendError(resp, 401, "Invalid email address or password.");
        return;
    }

    char token[AUTH_TOKEN_HEX_MAX];
    char token_hash[AUTH_HASH_HEX_MAX];
    if (!authGenerateSessionToken(token, sizeof(token)) ||
        !authHashSessionToken(token, token_hash, sizeof(token_hash))) {
        memset(&user, 0, sizeof(user));
        sendError(resp, 500, "Failed to create session.");
        return;
    }

    long long now_epoch = (long long)time(NULL);
    long long expires_at = now_epoch + AUTH_SESSION_TTL_SECONDS;
    (void)dbDeleteExpiredSessions(&app->db, now_epoch);

    db_res = dbCreateSession(&app->db, token_hash, user.user_id, now_epoch, expires_at);
    if (db_res != DB_OK) {
        memset(token, 0, sizeof(token));
        memset(&user, 0, sizeof(user));
        sendError(resp, 500, "Failed to save session.");
        return;
    }

    snprintf(resp->set_cookie, sizeof(resp->set_cookie),
             "medmate_session=%s; Path=/; HttpOnly; SameSite=Lax; Max-Age=%ld",
             token, (long)AUTH_SESSION_TTL_SECONDS);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 384)) {
        memset(token, 0, sizeof(token));
        memset(&user, 0, sizeof(user));
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "message", "Login successful.");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyString(&buf, "token", token);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "expires_at", expires_at);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKey(&buf, "user");
    appendPublicUserJson(&buf, &user);
    jsonBufAppendChar(&buf, '}');

    memset(token, 0, sizeof(token));
    memset(&user, 0, sizeof(user));
    setJsonResponse(resp, 200, &buf);
}

static void handleAuthLogout(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    if (req->auth_token != NULL && req->auth_token[0] != '\0') {
        char token_hash[AUTH_HASH_HEX_MAX];
        if (authHashSessionToken(req->auth_token, token_hash, sizeof(token_hash))) {
            (void)dbDeleteSession(&app->db, token_hash);
        }
    }

    /* Clear cookie regardless of whether token was present/valid. */
    snprintf(resp->set_cookie, sizeof(resp->set_cookie),
             "medmate_session=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0");

    /* Clear in-memory user data on logout. */
    freeMedicineList(&app->medicines);
    freeHeap(&app->pending_doses);
    initializeHeap(&app->pending_doses, 64);
    freeQueue(&app->reminders);
    freeDoseHistory(&app->history);
    app->active_user_id = 0;

    JsonBuf buf;
    if (!jsonBufInit(&buf, 128)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "message", "Logged out successfully.");
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleAuthMe(const User *auth_user, HttpResponse *resp) {
    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "user");
    appendPublicUserJson(&buf, auth_user);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

/* ---------------- Health Handler (Public) ---------------- */

static void handleHealth(MedMateApp *app, HttpResponse *resp) {
    char now_dt[DATETIME_STR_MAX];
    getCurrentDateTime(now_dt, sizeof(now_dt));

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "status", "ok");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyString(&buf, "service", "MedMate API");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyBool(&buf, "sqlite_connected", app->db.is_open);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyString(&buf, "server_time", now_dt);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

/* ---------------- Protected Resource Handlers ---------------- */

static void handleGetMedicines(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));

    char search_query[MEDICINE_NAME_MAX] = {0};
    bool has_search = getQueryParam(req->query, "search", search_query, sizeof(search_query)) &&
                      search_query[0] != '\0';

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "medicines");
    jsonBufAppendChar(&buf, '[');

    size_t count = 0;
    if (has_search && app->medicines.count > 0) {
        Medicine **matches = (Medicine **)malloc(sizeof(Medicine *) * app->medicines.count);
        if (matches == NULL) {
            jsonBufFree(&buf);
            setJsonResponse(resp, 500, NULL);
            return;
        }
        size_t found = linearSearchByNameContains(&app->medicines, search_query,
                                                  matches, app->medicines.count);
        for (size_t i = 0; i < found; i++) {
            if (i > 0) jsonBufAppendChar(&buf, ',');
            appendMedicineJson(&buf, matches[i], ref_date, app->near_expiry_days);
        }
        count = found;
        free(matches);
    } else if (!has_search) {
        const Medicine *curr = app->medicines.head;
        while (curr != NULL) {
            if (count > 0) jsonBufAppendChar(&buf, ',');
            appendMedicineJson(&buf, curr, ref_date, app->near_expiry_days);
            count++;
            curr = curr->next;
        }
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)count);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetMedicineById(MedMateApp *app, int id, HttpResponse *resp) {
    Medicine *med = linearSearchById(&app->medicines, id);
    if (med == NULL) {
        sendError(resp, 404, "Medicine not found");
        return;
    }

    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    appendMedicineJson(&buf, med, ref_date, app->near_expiry_days);
    setJsonResponse(resp, 200, &buf);
}

static void handleCreateMedicine(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    JsonObject obj;
    char parse_err[128] = {0};
    if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
        sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
        return;
    }

    Medicine med;
    memset(&med, 0, sizeof(med));

    bool has_id = false, has_name = false, has_qty = false, has_expiry = false;
    bool has_dosage = false, has_notes = false;

    if (!jsonGetInt(&obj, "medicine_id", &med.medicine_id, &has_id) ||
        !jsonGetString(&obj, "medicine_name", med.medicine_name, sizeof(med.medicine_name), &has_name) ||
        !jsonGetInt(&obj, "quantity", &med.quantity, &has_qty) ||
        !jsonGetString(&obj, "expiry_date", med.expiry_date, sizeof(med.expiry_date), &has_expiry) ||
        !jsonGetString(&obj, "dosage_description", med.dosage_description, sizeof(med.dosage_description), &has_dosage) ||
        !jsonGetString(&obj, "notes", med.notes, sizeof(med.notes), &has_notes)) {
        jsonFreeObject(&obj);
        sendError(resp, 400, "Invalid field type in medicine payload");
        return;
    }
    jsonFreeObject(&obj);

    if (!has_name || !has_qty || !has_expiry) {
        sendError(resp, 400, "Required fields: medicine_name, quantity, expiry_date");
        return;
    }

    if (!has_id) {
        DbResult id_res = dbGetNextMedicineId(&app->db, &med.medicine_id);
        if (id_res != DB_OK) {
            sendError(resp, 500, dbResultToString(id_res));
            return;
        }
    }

    MedicineResult val_res = validateMedicineInput(med.medicine_id, med.medicine_name,
                                                   med.quantity, med.expiry_date);
    if (val_res != MED_OK) {
        sendError(resp, 400, medicineResultToString(val_res));
        return;
    }

    DbResult db_res = dbInsertMedicineForUser(&app->db, app->active_user_id, &med);
    if (db_res != DB_OK) {
        sendError(resp, mapDbStatusToHttp(db_res),
                  db_res == DB_ERR_CONFLICT ? "Medicine ID already exists" : dbResultToString(db_res));
        return;
    }

    MedicineResult list_res = addMedicine(&app->medicines,
                                          med.medicine_id,
                                          med.medicine_name,
                                          med.quantity,
                                          med.expiry_date,
                                          med.dosage_description,
                                          med.notes);
    if (list_res != MED_OK) {
        (void)appReloadFromDb(app);
    }

    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));
    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    appendMedicineJson(&buf, &med, ref_date, app->near_expiry_days);
    setJsonResponse(resp, 201, &buf);
}

static void handleUpdateMedicine(MedMateApp *app, int id, const HttpRequest *req, HttpResponse *resp) {
    Medicine *existing = linearSearchById(&app->medicines, id);
    if (existing == NULL) {
        sendError(resp, 404, "Medicine not found");
        return;
    }

    JsonObject obj;
    char parse_err[128] = {0};
    if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
        sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
        return;
    }

    Medicine updated = *existing;
    updated.medicine_id = id;
    updated.next = NULL;

    bool has_name = false, has_qty = false, has_expiry = false;
    bool has_dosage = false, has_notes = false;
    char name_buf[MEDICINE_NAME_MAX] = {0};
    char expiry_buf[DATE_STR_MAX] = {0};
    char dosage_buf[DOSAGE_MAX] = {0};
    char notes_buf[NOTES_MAX] = {0};
    int qty_val = 0;

    if (!jsonGetString(&obj, "medicine_name", name_buf, sizeof(name_buf), &has_name) ||
        !jsonGetInt(&obj, "quantity", &qty_val, &has_qty) ||
        !jsonGetString(&obj, "expiry_date", expiry_buf, sizeof(expiry_buf), &has_expiry) ||
        !jsonGetString(&obj, "dosage_description", dosage_buf, sizeof(dosage_buf), &has_dosage) ||
        !jsonGetString(&obj, "notes", notes_buf, sizeof(notes_buf), &has_notes)) {
        jsonFreeObject(&obj);
        sendError(resp, 400, "Invalid field type in medicine update payload");
        return;
    }
    jsonFreeObject(&obj);

    if (has_name) copyStringSafe(updated.medicine_name, sizeof(updated.medicine_name), name_buf);
    if (has_qty) updated.quantity = qty_val;
    if (has_expiry) copyStringSafe(updated.expiry_date, sizeof(updated.expiry_date), expiry_buf);
    if (has_dosage) copyStringSafe(updated.dosage_description, sizeof(updated.dosage_description), dosage_buf);
    if (has_notes) copyStringSafe(updated.notes, sizeof(updated.notes), notes_buf);

    MedicineResult val_res = validateMedicineInput(updated.medicine_id, updated.medicine_name,
                                                   updated.quantity, updated.expiry_date);
    if (val_res != MED_OK) {
        sendError(resp, 400, medicineResultToString(val_res));
        return;
    }

    DbResult db_res = dbUpdateMedicineForUser(&app->db, app->active_user_id, &updated);
    if (db_res != DB_OK) {
        sendError(resp, mapDbStatusToHttp(db_res), dbResultToString(db_res));
        return;
    }

    updateMedicine(&app->medicines,
                   updated.medicine_id,
                   updated.medicine_name,
                   updated.quantity,
                   updated.expiry_date,
                   updated.dosage_description,
                   updated.notes);
    appRebuildReminders(app);

    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));
    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    appendMedicineJson(&buf, &updated, ref_date, app->near_expiry_days);
    setJsonResponse(resp, 200, &buf);
}

static void handleDeleteMedicine(MedMateApp *app, int id, HttpResponse *resp) {
    DbResult db_res = dbDeleteMedicineForUser(&app->db, app->active_user_id, id);
    if (db_res != DB_OK) {
        sendError(resp, mapDbStatusToHttp(db_res),
                  db_res == DB_ERR_NOT_FOUND ? "Medicine not found" : dbResultToString(db_res));
        return;
    }

    appReloadFromDb(app);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 128)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "message", "Medicine deleted");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "medicine_id", id);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static bool resolveThresholdParam(const MedMateApp *app, const HttpRequest *req, int *out_threshold) {
    *out_threshold = app->near_expiry_days;
    char val_str[16];
    if (getQueryParam(req->query, "threshold", val_str, sizeof(val_str))) {
        return parseNonNegativeIntStrict(val_str, out_threshold);
    }
    return true;
}

static void handleGetExpiry(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    int threshold = 0;
    if (!resolveThresholdParam(app, req, &threshold)) {
        sendError(resp, 400, "Query parameter 'threshold' must be a non-negative integer");
        return;
    }

    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "reference_date", ref_date);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "near_expiry_threshold_days", threshold);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKey(&buf, "medicines");
    jsonBufAppendChar(&buf, '[');

    size_t count = app->medicines.count;
    if (count > 0) {
        Medicine **sorted = (Medicine **)malloc(sizeof(Medicine *) * count);
        if (sorted == NULL) {
            jsonBufFree(&buf);
            setJsonResponse(resp, 500, NULL);
            return;
        }
        size_t sorted_count = getMedicinesSortedByExpiry(&app->medicines, sorted, count);
        for (size_t i = 0; i < sorted_count; i++) {
            if (i > 0) jsonBufAppendChar(&buf, ',');
            appendMedicineJson(&buf, sorted[i], ref_date, threshold);
        }
        free(sorted);
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)count);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetExpirySummary(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    int threshold = 0;
    if (!resolveThresholdParam(app, req, &threshold)) {
        sendError(resp, 400, "Query parameter 'threshold' must be a non-negative integer");
        return;
    }

    char ref_date[DATE_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));

    size_t valid = 0, near_exp = 0, expired = 0;
    countByExpiryStatus(&app->medicines, ref_date, threshold, &valid, &near_exp, &expired);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "reference_date", ref_date);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "near_expiry_threshold_days", threshold);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "total", (long long)app->medicines.count);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "valid", (long long)valid);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "near_expiry", (long long)near_exp);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "expired", (long long)expired);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetDoses(MedMateApp *app, HttpResponse *resp) {
    char now_dt[DATETIME_STR_MAX];
    getCurrentDateTime(now_dt, sizeof(now_dt));
    appRefreshMissedDoses(app, now_dt, NULL);

    Dose *doses = NULL;
    size_t count = 0;
    DbResult db_res = dbGetAllDosesForUser(&app->db, app->active_user_id, &doses, &count);
    if (db_res != DB_OK) {
        sendError(resp, 500, dbResultToString(db_res));
        return;
    }

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        free(doses);
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "doses");
    jsonBufAppendChar(&buf, '[');
    for (size_t i = 0; i < count; i++) {
        if (i > 0) jsonBufAppendChar(&buf, ',');
        appendDoseJson(&buf, &app->medicines, &doses[i]);
    }
    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)count);
    jsonBufAppendChar(&buf, '}');

    free(doses);
    setJsonResponse(resp, 200, &buf);
}

static void handleCreateDose(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    JsonObject obj;
    char parse_err[128] = {0};
    if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
        sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
        return;
    }

    Dose dose;
    memset(&dose, 0, sizeof(dose));
    dose.status = DOSE_PENDING;

    bool has_dose_id = false, has_med_id = false, has_dt = false;
    if (!jsonGetInt(&obj, "dose_id", &dose.dose_id, &has_dose_id) ||
        !jsonGetInt(&obj, "medicine_id", &dose.medicine_id, &has_med_id) ||
        !jsonGetString(&obj, "scheduled_date_time", dose.scheduled_date_time,
                       sizeof(dose.scheduled_date_time), &has_dt)) {
        jsonFreeObject(&obj);
        sendError(resp, 400, "Invalid field type in dose payload");
        return;
    }
    jsonFreeObject(&obj);

    if (!has_med_id || !has_dt) {
        sendError(resp, 400, "Required fields: medicine_id, scheduled_date_time");
        return;
    }
    if (dose.medicine_id <= 0) {
        sendError(resp, 400, "medicine_id must be a positive integer");
        return;
    }
    if (!isValidDateTime(dose.scheduled_date_time)) {
        sendError(resp, 400, "Invalid scheduled_date_time (expected YYYY-MM-DD HH:MM)");
        return;
    }
    /* Strict ownership check: medicine must belong to authenticated user. */
    if (linearSearchById(&app->medicines, dose.medicine_id) == NULL) {
        sendError(resp, 404, "Referenced medicine_id does not exist");
        return;
    }

    if (!has_dose_id) {
        DbResult id_res = dbGetNextDoseId(&app->db, &dose.dose_id);
        if (id_res != DB_OK) {
            sendError(resp, 500, dbResultToString(id_res));
            return;
        }
    } else if (dose.dose_id <= 0) {
        sendError(resp, 400, "dose_id must be a positive integer");
        return;
    }

    DbResult db_res = dbInsertDoseForUser(&app->db, app->active_user_id, &dose);
    if (db_res != DB_OK) {
        sendError(resp, mapDbStatusToHttp(db_res),
                  db_res == DB_ERR_CONFLICT ? "Dose ID already exists" : dbResultToString(db_res));
        return;
    }

    dbLoadPendingDosesForUser(&app->db, app->active_user_id, &app->pending_doses);
    appRebuildReminders(app);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    appendDoseJson(&buf, &app->medicines, &dose);
    setJsonResponse(resp, 201, &buf);
}

static void handleMarkDoseTaken(MedMateApp *app, int dose_id, const HttpRequest *req, HttpResponse *resp) {
    Dose dose;
    DbResult get_res = dbGetDoseByIdForUser(&app->db, app->active_user_id, dose_id, &dose);
    if (get_res == DB_ERR_NOT_FOUND) {
        sendError(resp, 404, "Dose not found");
        return;
    }
    if (get_res != DB_OK) {
        sendError(resp, 500, dbResultToString(get_res));
        return;
    }

    if (dose.status != DOSE_PENDING) {
        sendError(resp, 409, "Dose is already marked Taken or Missed");
        return;
    }

    char taken_dt[DATETIME_STR_MAX];
    getCurrentDateTime(taken_dt, sizeof(taken_dt));

    if (req->body != NULL && req->body[0] != '\0') {
        JsonObject obj;
        char parse_err[128] = {0};
        if (!jsonParseObject(req->body, &obj, parse_err, sizeof(parse_err))) {
            sendError(resp, 400, parse_err[0] ? parse_err : "Invalid JSON payload");
            return;
        }
        bool has_rec = false;
        char rec_buf[DATETIME_STR_MAX] = {0};
        if (!jsonGetString(&obj, "recorded_date_time", rec_buf, sizeof(rec_buf), &has_rec)) {
            jsonFreeObject(&obj);
            sendError(resp, 400, "Invalid recorded_date_time field");
            return;
        }
        jsonFreeObject(&obj);
        if (has_rec && rec_buf[0] != '\0') {
            if (!isValidDateTime(rec_buf)) {
                sendError(resp, 400, "Invalid recorded_date_time (expected YYYY-MM-DD HH:MM)");
                return;
            }
            copyStringSafe(taken_dt, sizeof(taken_dt), rec_buf);
        }
    }

    DbResult res = dbBeginTransaction(&app->db);
    if (res != DB_OK) {
        sendError(resp, 500, dbResultToString(res));
        return;
    }

    res = dbUpdateDoseStatusForUser(&app->db, app->active_user_id, dose_id, DOSE_TAKEN);
    if (res != DB_OK) {
        dbRollbackTransaction(&app->db);
        sendError(resp, mapDbStatusToHttp(res), dbResultToString(res));
        return;
    }

    DoseHistoryEntry entry;
    entry.dose_id = dose.dose_id;
    entry.medicine_id = dose.medicine_id;
    copyStringSafe(entry.scheduled_date_time, sizeof(entry.scheduled_date_time),
                   dose.scheduled_date_time);
    copyStringSafe(entry.recorded_date_time, sizeof(entry.recorded_date_time), taken_dt);
    entry.status = DOSE_TAKEN;
    copyStringSafe(entry.note, sizeof(entry.note), "Dose taken as scheduled.");
    entry.next = NULL;

    res = dbInsertDoseHistoryForUser(&app->db, app->active_user_id, &entry);
    if (res != DB_OK) {
        dbRollbackTransaction(&app->db);
        sendError(resp, 500, dbResultToString(res));
        return;
    }

    res = dbCommitTransaction(&app->db);
    if (res != DB_OK) {
        dbRollbackTransaction(&app->db);
        sendError(resp, 500, dbResultToString(res));
        return;
    }

    dose.status = DOSE_TAKEN;
    dbLoadPendingDosesForUser(&app->db, app->active_user_id, &app->pending_doses);
    dbLoadDoseHistoryForUser(&app->db, app->active_user_id, &app->history);
    appRebuildReminders(app);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 256)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "message", "Dose marked as taken");
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKey(&buf, "dose");
    appendDoseJson(&buf, &app->medicines, &dose);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetUpcomingDoses(MedMateApp *app, HttpResponse *resp) {
    char now_dt[DATETIME_STR_MAX];
    getCurrentDateTime(now_dt, sizeof(now_dt));
    appRefreshMissedDoses(app, now_dt, NULL);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "doses");
    jsonBufAppendChar(&buf, '[');

    size_t emitted = 0;
    if (!isHeapEmpty(&app->pending_doses)) {
        DoseMinHeap temp;
        if (initializeHeap(&temp, app->pending_doses.size) == HEAP_OK) {
            for (size_t i = 0; i < app->pending_doses.size; i++) {
                temp.data[i] = app->pending_doses.data[i];
            }
            temp.size = app->pending_doses.size;

            Dose curr;
            while (extractEarliestDose(&temp, &curr) == HEAP_OK) {
                if (emitted > 0) jsonBufAppendChar(&buf, ',');
                appendDoseJson(&buf, &app->medicines, &curr);
                emitted++;
            }
            freeHeap(&temp);
        }
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)emitted);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetMissedDoses(MedMateApp *app, HttpResponse *resp) {
    char now_dt[DATETIME_STR_MAX];
    getCurrentDateTime(now_dt, sizeof(now_dt));

    size_t newly_marked = 0;
    DbResult ref_res = appRefreshMissedDoses(app, now_dt, &newly_marked);
    if (ref_res != DB_OK) {
        sendError(resp, 500, dbResultToString(ref_res));
        return;
    }

    Dose *doses = NULL;
    size_t total = 0;
    DbResult db_res = dbGetAllDosesForUser(&app->db, app->active_user_id, &doses, &total);
    if (db_res != DB_OK) {
        sendError(resp, 500, dbResultToString(db_res));
        return;
    }

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        free(doses);
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "safety_advisory", MISSED_DOSE_ADVISORY);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "grace_period_minutes", app->missed_grace_minutes);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "newly_marked_missed", (long long)newly_marked);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKey(&buf, "doses");
    jsonBufAppendChar(&buf, '[');

    size_t missed_count = 0;
    for (size_t i = 0; i < total; i++) {
        if (doses[i].status == DOSE_MISSED) {
            if (missed_count > 0) jsonBufAppendChar(&buf, ',');
            appendDoseJson(&buf, &app->medicines, &doses[i]);
            missed_count++;
        }
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)missed_count);
    jsonBufAppendChar(&buf, '}');

    free(doses);
    setJsonResponse(resp, 200, &buf);
}

static void handleGetReminders(MedMateApp *app, HttpResponse *resp) {
    char now_dt[DATETIME_STR_MAX];
    getCurrentDateTime(now_dt, sizeof(now_dt));
    appRefreshMissedDoses(app, now_dt, NULL);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "reminders");
    jsonBufAppendChar(&buf, '[');

    const ReminderNode *curr = app->reminders.front;
    size_t count = 0;
    while (curr != NULL) {
        if (count > 0) jsonBufAppendChar(&buf, ',');
        jsonBufAppendChar(&buf, '{');
        jsonBufAppendKeyInt(&buf, "dose_id", curr->data.dose_id);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyInt(&buf, "medicine_id", curr->data.medicine_id);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "reminder_message", curr->data.reminder_message);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "scheduled_time", curr->data.scheduled_time);
        jsonBufAppendChar(&buf, '}');
        count++;
        curr = curr->next;
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)count);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetHistory(MedMateApp *app, HttpResponse *resp) {
    JsonBuf buf;
    if (!jsonBufInit(&buf, 512)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKey(&buf, "history");
    jsonBufAppendChar(&buf, '[');

    const DoseHistoryEntry *curr = app->history.head;
    size_t count = 0;
    while (curr != NULL) {
        if (count > 0) jsonBufAppendChar(&buf, ',');
        jsonBufAppendChar(&buf, '{');
        jsonBufAppendKeyInt(&buf, "dose_id", curr->dose_id);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyInt(&buf, "medicine_id", curr->medicine_id);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "scheduled_date_time", curr->scheduled_date_time);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "recorded_date_time", curr->recorded_date_time);
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "status", doseStatusToString(curr->status));
        jsonBufAppendChar(&buf, ',');
        jsonBufAppendKeyString(&buf, "note", curr->note);
        jsonBufAppendChar(&buf, '}');
        count++;
        curr = curr->next;
    }

    jsonBufAppendChar(&buf, ']');
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "count", (long long)count);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

static void handleGetDashboard(MedMateApp *app, HttpResponse *resp) {
    char ref_date[DATE_STR_MAX];
    char now_dt[DATETIME_STR_MAX];
    getCurrentDate(ref_date, sizeof(ref_date));
    getCurrentDateTime(now_dt, sizeof(now_dt));

    appRefreshMissedDoses(app, now_dt, NULL);

    size_t valid_meds = 0, near_expiry_meds = 0, expired_meds = 0;
    countByExpiryStatus(&app->medicines, ref_date, app->near_expiry_days,
                        &valid_meds, &near_expiry_meds, &expired_meds);

    Dose *doses = NULL;
    size_t total_doses = 0;
    DbResult db_res = dbGetAllDosesForUser(&app->db, app->active_user_id, &doses, &total_doses);
    if (db_res != DB_OK) {
        sendError(resp, 500, dbResultToString(db_res));
        return;
    }

    size_t todays_doses = 0, taken_doses = 0, pending_doses = 0, missed_doses = 0;
    for (size_t i = 0; i < total_doses; i++) {
        if (strncmp(doses[i].scheduled_date_time, ref_date, 10) == 0) {
            todays_doses++;
        }
        if (doses[i].status == DOSE_TAKEN) {
            taken_doses++;
        } else if (doses[i].status == DOSE_PENDING) {
            pending_doses++;
        } else if (doses[i].status == DOSE_MISSED) {
            missed_doses++;
        }
    }
    free(doses);

    JsonBuf buf;
    if (!jsonBufInit(&buf, 384)) {
        setJsonResponse(resp, 500, NULL);
        return;
    }

    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "reference_date", ref_date);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "total_medicines", (long long)app->medicines.count);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "active_medicines", (long long)(valid_meds + near_expiry_meds));
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "expired_medicines", (long long)expired_meds);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "near_expiry_medicines", (long long)near_expiry_meds);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "todays_scheduled_doses", (long long)todays_doses);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "taken_doses", (long long)taken_doses);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "pending_doses", (long long)pending_doses);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "missed_doses", (long long)missed_doses);
    jsonBufAppendChar(&buf, ',');
    jsonBufAppendKeyInt(&buf, "upcoming_reminders", (long long)app->reminders.count);
    jsonBufAppendChar(&buf, '}');
    setJsonResponse(resp, 200, &buf);
}

/* ---------------- Central Router ---------------- */

void apiDispatch(MedMateApp *app, const HttpRequest *req, HttpResponse *resp) {
    if (resp == NULL) {
        return;
    }
    resp->status_code = 500;
    resp->body = NULL;
    resp->body_len = 0;
    resp->set_cookie[0] = '\0';
    copyStringSafe(resp->content_type, sizeof(resp->content_type), "application/json");

    if (app == NULL || req == NULL || req->method == NULL || req->path == NULL) {
        sendError(resp, 400, "Invalid HTTP request");
        return;
    }

    const char *method = req->method;
    const char *path = req->path;

    /* Public: Health */
    if (strcmp(path, "/api/health") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleHealth(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Public: Auth register, login, logout */
    if (strcmp(path, "/api/auth/register") == 0) {
        if (strcmp(method, "POST") == 0) {
            handleAuthRegister(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strcmp(path, "/api/auth/login") == 0) {
        if (strcmp(method, "POST") == 0) {
            handleAuthLogin(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strcmp(path, "/api/auth/logout") == 0) {
        if (strcmp(method, "POST") == 0) {
            handleAuthLogout(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* All endpoints below REQUIRE a valid authenticated session! */
    User auth_user;
    memset(&auth_user, 0, sizeof(auth_user));
    if (!authenticateRequest(app, req, &auth_user)) {
        sendError(resp, 401, "Authentication required");
        return;
    }

    if (strcmp(path, "/api/auth/me") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleAuthMe(&auth_user, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        memset(&auth_user, 0, sizeof(auth_user));
        return;
    }

    /* Hydrate C DSA structures strictly for the authenticated user_id. */
    DbResult sync_res = appSyncUserContext(app, auth_user.user_id);
    memset(&auth_user, 0, sizeof(auth_user));
    if (sync_res != DB_OK) {
        sendError(resp, 500, "Failed to load user records");
        return;
    }

    /* Medicines collection */
    if (strcmp(path, "/api/medicines") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetMedicines(app, req, resp);
        } else if (strcmp(method, "POST") == 0) {
            handleCreateMedicine(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Medicines item: /api/medicines/{id} */
    if (strncmp(path, "/api/medicines/", 15) == 0) {
        int id = 0;
        if (!extractPathId(path, "/api/medicines/", NULL, &id)) {
            sendError(resp, 400, "Invalid medicine ID in URL");
            return;
        }
        if (strcmp(method, "GET") == 0) {
            handleGetMedicineById(app, id, resp);
        } else if (strcmp(method, "PUT") == 0) {
            handleUpdateMedicine(app, id, req, resp);
        } else if (strcmp(method, "DELETE") == 0) {
            handleDeleteMedicine(app, id, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Expiry */
    if (strcmp(path, "/api/expiry") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetExpiry(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strcmp(path, "/api/expiry/summary") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetExpirySummary(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Doses */
    if (strcmp(path, "/api/doses") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetDoses(app, resp);
        } else if (strcmp(method, "POST") == 0) {
            handleCreateDose(app, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strcmp(path, "/api/doses/upcoming") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetUpcomingDoses(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strcmp(path, "/api/doses/missed") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetMissedDoses(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }
    if (strncmp(path, "/api/doses/", 11) == 0 && strstr(path, "/taken") != NULL) {
        int dose_id = 0;
        if (!extractPathId(path, "/api/doses/", "/taken", &dose_id)) {
            sendError(resp, 400, "Invalid dose ID in URL");
            return;
        }
        if (strcmp(method, "PUT") == 0) {
            handleMarkDoseTaken(app, dose_id, req, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Reminders */
    if (strcmp(path, "/api/reminders") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetReminders(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* Dashboard */
    if (strcmp(path, "/api/dashboard") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetDashboard(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    /* History */
    if (strcmp(path, "/api/history") == 0) {
        if (strcmp(method, "GET") == 0) {
            handleGetHistory(app, resp);
        } else {
            sendError(resp, 405, "Method not allowed");
        }
        return;
    }

    sendError(resp, 404, "Endpoint not found");
}
