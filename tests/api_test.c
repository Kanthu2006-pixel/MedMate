#include "api.h"
#include "json_utils.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *API_TEST_DB = "build/test_api_medmate.db";

static HttpResponse callApiAuth(MedMateApp *app,
                                const char *method,
                                const char *path,
                                const char *query,
                                const char *body,
                                const char *token) {
    HttpRequest req;
    req.method = method;
    req.path = path;
    req.query = query ? query : "";
    req.body = body ? body : "";
    req.auth_token = token ? token : "";

    HttpResponse resp;
    apiDispatch(app, &req, &resp);
    if (resp.body != NULL) {
        JsonObject obj;
        char err[128] = {0};
        if (!jsonParseObject(resp.body, &obj, err, sizeof(err))) {
            fprintf(stderr, "Invalid JSON from %s %s (%s): %s\n", method, path, err, resp.body);
            assert(0);
        }
        jsonFreeObject(&obj);
    }
    return resp;
}

static void loginTestUser(MedMateApp *app, char *out_token, size_t out_size) {
    HttpResponse reg = callApiAuth(
        app, "POST", "/api/auth/register", "",
        "{\"full_name\":\"Test User\",\"email\":\"tester@example.com\",\"password\":\"MedMate123\",\"confirm_password\":\"MedMate123\"}",
        ""
    );
    assert(reg.status_code == 201);
    httpResponseFree(&reg);

    HttpResponse login = callApiAuth(
        app, "POST", "/api/auth/login", "",
        "{\"email\":\"tester@example.com\",\"password\":\"MedMate123\"}",
        ""
    );
    assert(login.status_code == 200);

    JsonObject obj;
    char err[128] = {0};
    assert(jsonParseObject(login.body, &obj, err, sizeof(err)));
    bool found = false;
    assert(jsonGetString(&obj, "token", out_token, out_size, &found) && found);
    jsonFreeObject(&obj);
    httpResponseFree(&login);
}

static void testJsonEscapingAndStrictParsing(void) {
    JsonBuf buf;
    assert(jsonBufInit(&buf, 32));
    jsonBufAppendChar(&buf, '{');
    jsonBufAppendKeyString(&buf, "note", "Take \"1\" tab\\cap\nwith water");
    jsonBufAppendChar(&buf, '}');

    JsonObject obj;
    char err[128] = {0};
    assert(jsonParseObject(buf.data, &obj, err, sizeof(err)) == true);
    char val[128] = {0};
    bool found = false;
    assert(jsonGetString(&obj, "note", val, sizeof(val), &found) == true);
    assert(found == true);
    assert(strcmp(val, "Take \"1\" tab\\cap\nwith water") == 0);
    jsonFreeObject(&obj);
    jsonBufFree(&buf);

    assert(jsonParseObject("{bad json", &obj, err, sizeof(err)) == false);
    assert(jsonParseObject("{\"a\":1} trailing", &obj, err, sizeof(err)) == false);
    assert(jsonParseObject("[1,2,3]", &obj, err, sizeof(err)) == false);
    printf("[PASS] api: safe JSON escaping and strict parser\n");
}

static void testFullApiWorkflowAndRestartPersistence(void) {
    remove(API_TEST_DB);
    char token[AUTH_TOKEN_HEX_MAX] = {0};

    {
        MedMateApp app;
        assert(appInit(&app, API_TEST_DB, 16) == DB_OK);

        /* Health check is public */
        HttpResponse r = callApiAuth(&app, "GET", "/api/health", "", "", "");
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"sqlite_connected\":true") != NULL);
        httpResponseFree(&r);

        /* Protected endpoints reject unauthenticated access with 401 */
        r = callApiAuth(&app, "GET", "/api/dashboard", "", "", "");
        assert(r.status_code == 401);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/medicines", "", "", "");
        assert(r.status_code == 401);
        httpResponseFree(&r);

        /* Register & login */
        loginTestUser(&app, token, sizeof(token));

        /* 1. Add medicines (including special characters to verify safe JSON escaping) */
        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_id\":1,\"medicine_name\":\"Amoxicillin \\\"500mg\\\"\",\"quantity\":14,\"expiry_date\":\"2026-12-23\",\"dosage_description\":\"1 cap every 8h\",\"notes\":\"Full course\"}",
                        token);
        assert(r.status_code == 201);
        assert(strstr(r.body, "\\\"500mg\\\"") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_id\":2,\"medicine_name\":\"Expired Aspirin\",\"quantity\":5,\"expiry_date\":\"2025-01-10\",\"dosage_description\":\"1 tab\",\"notes\":\"Old\"}",
                        token);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_id\":3,\"medicine_name\":\"Paracetamol 500mg\",\"quantity\":20,\"expiry_date\":\"2028-06-15\",\"dosage_description\":\"1 tab after meals\",\"notes\":\"Fever\"}",
                        token);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        /* 2. Reject duplicate medicine ID (409) */
        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_id\":1,\"medicine_name\":\"Dup\",\"quantity\":1,\"expiry_date\":\"2027-01-01\"}",
                        token);
        assert(r.status_code == 409);
        httpResponseFree(&r);

        /* 3. Retrieve all medicines, single medicine, and search */
        r = callApiAuth(&app, "GET", "/api/medicines", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":3") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/medicines/1", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"medicine_id\":1") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/medicines/999", "", "", token);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/medicines", "search=para", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        httpResponseFree(&r);

        /* 4. Update medicine */
        r = callApiAuth(&app, "PUT", "/api/medicines/3", "",
                        "{\"quantity\":30,\"notes\":\"Refilled pack\"}", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"quantity\":30") != NULL);
        assert(strstr(r.body, "Refilled pack") != NULL);
        httpResponseFree(&r);

        /* 5. Malformed JSON and validation errors (400) */
        r = callApiAuth(&app, "POST", "/api/medicines", "", "{malformed", token);
        assert(r.status_code == 400);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_name\":\"Bad\",\"quantity\":-2,\"expiry_date\":\"2027-01-01\"}",
                        token);
        assert(r.status_code == 400);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_name\":\"BadDate\",\"quantity\":1,\"expiry_date\":\"2026-02-30\"}",
                        token);
        assert(r.status_code == 400);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/medicines", "",
                        "{\"medicine_name\":\"MissingFields\"}", token);
        assert(r.status_code == 400);
        httpResponseFree(&r);

        /* 6. Expiry report & summary (Insertion Sort puts Expired Aspirin first) */
        r = callApiAuth(&app, "GET", "/api/expiry", "", "", token);
        assert(r.status_code == 200);
        char *pos_exp = strstr(r.body, "\"medicine_id\":2");
        char *pos_valid = strstr(r.body, "\"medicine_id\":3");
        assert(pos_exp != NULL && pos_valid != NULL && pos_exp < pos_valid);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/expiry/summary", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"total\":3") != NULL);
        assert(strstr(r.body, "\"expired\":1") != NULL);
        httpResponseFree(&r);

        /* 7. Schedule doses */
        r = callApiAuth(&app, "POST", "/api/doses", "",
                        "{\"medicine_id\":999,\"scheduled_date_time\":\"2027-01-01 08:00\"}", token);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/doses", "",
                        "{\"medicine_id\":1,\"scheduled_date_time\":\"bad-time\"}", token);
        assert(r.status_code == 400);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/doses", "",
                        "{\"dose_id\":1,\"medicine_id\":1,\"scheduled_date_time\":\"2027-05-01 18:00\"}",
                        token);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/doses", "",
                        "{\"dose_id\":2,\"medicine_id\":3,\"scheduled_date_time\":\"2027-05-01 08:00\"}",
                        token);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        r = callApiAuth(&app, "POST", "/api/doses", "",
                        "{\"dose_id\":3,\"medicine_id\":1,\"scheduled_date_time\":\"2025-01-01 08:00\"}",
                        token);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        /* 8. Mark dose #2 as taken */
        r = callApiAuth(&app, "PUT", "/api/doses/2/taken", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"status\":\"Taken\"") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "PUT", "/api/doses/2/taken", "", "", token);
        assert(r.status_code == 409);
        httpResponseFree(&r);

        /* 9. Missed & Upcoming */
        r = callApiAuth(&app, "GET", "/api/doses/missed", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        assert(strstr(r.body, "\"dose_id\":3") != NULL);
        assert(strstr(r.body, "Do not take an extra or double dose") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/doses/upcoming", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        assert(strstr(r.body, "\"dose_id\":1") != NULL);
        httpResponseFree(&r);

        /* 10. Reminders */
        r = callApiAuth(&app, "GET", "/api/reminders", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        assert(strstr(r.body, "\"dose_id\":1") != NULL);
        httpResponseFree(&r);

        /* 11. History */
        r = callApiAuth(&app, "GET", "/api/history", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":2") != NULL);
        httpResponseFree(&r);

        /* 12. Dashboard */
        r = callApiAuth(&app, "GET", "/api/dashboard", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"total_medicines\":3") != NULL);
        assert(strstr(r.body, "\"expired_medicines\":1") != NULL);
        assert(strstr(r.body, "\"taken_doses\":1") != NULL);
        assert(strstr(r.body, "\"pending_doses\":1") != NULL);
        assert(strstr(r.body, "\"missed_doses\":1") != NULL);
        assert(strstr(r.body, "\"upcoming_reminders\":1") != NULL);
        httpResponseFree(&r);

        /* 13. Delete medicine #2 */
        r = callApiAuth(&app, "DELETE", "/api/medicines/2", "", "", token);
        assert(r.status_code == 200);
        httpResponseFree(&r);

        r = callApiAuth(&app, "DELETE", "/api/medicines/2", "", "", token);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        /* 14. Unknown route returns 404 */
        r = callApiAuth(&app, "GET", "/api/unknown", "", "", token);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        appFree(&app);
    }

    /* Restart and verify session + persisted records remain intact */
    {
        MedMateApp app;
        assert(appInit(&app, API_TEST_DB, 16) == DB_OK);

        HttpResponse r = callApiAuth(&app, "GET", "/api/dashboard", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"total_medicines\":2") != NULL);
        assert(strstr(r.body, "\"expired_medicines\":0") != NULL);
        assert(strstr(r.body, "\"taken_doses\":1") != NULL);
        assert(strstr(r.body, "\"pending_doses\":1") != NULL);
        assert(strstr(r.body, "\"missed_doses\":1") != NULL);
        assert(strstr(r.body, "\"upcoming_reminders\":1") != NULL);
        httpResponseFree(&r);

        r = callApiAuth(&app, "GET", "/api/history", "", "", token);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":2") != NULL);
        httpResponseFree(&r);

        appFree(&app);
    }

    remove(API_TEST_DB);
    printf("[PASS] api: authenticated CRUD, 401 guard, validation, expiry, doses, missed safety, dashboard, and restart persistence\n");
}

int main(void) {
    testJsonEscapingAndStrictParsing();
    testFullApiWorkflowAndRestartPersistence();
    printf("All api_test checks passed.\n");
    return 0;
}
