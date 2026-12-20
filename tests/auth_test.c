#include "api.h"
#include "auth.h"
#include "json_utils.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *AUTH_TEST_DB = "build/test_auth_medmate.db";

static HttpResponse callApi(MedMateApp *app,
                            const char *method,
                            const char *path,
                            const char *body,
                            const char *token) {
    HttpRequest req;
    req.method = method;
    req.path = path;
    req.query = "";
    req.body = body ? body : "";
    req.auth_token = token ? token : "";

    HttpResponse resp;
    apiDispatch(app, &req, &resp);
    return resp;
}

static void extractToken(const char *json_body, char *out_token, size_t out_size) {
    JsonObject obj;
    char err[128] = {0};
    assert(jsonParseObject(json_body, &obj, err, sizeof(err)));
    bool found = false;
    assert(jsonGetString(&obj, "token", out_token, out_size, &found) && found);
    assert(strlen(out_token) == AUTH_TOKEN_BYTES * 2);
    jsonFreeObject(&obj);
}

static void testCryptoPrimitives(void) {
    assert(authCryptoAvailable() == true);

    char salt1[AUTH_SALT_HEX_MAX], salt2[AUTH_SALT_HEX_MAX];
    assert(authGenerateSaltHex(salt1, sizeof(salt1)));
    assert(authGenerateSaltHex(salt2, sizeof(salt2)));
    assert(strcmp(salt1, salt2) != 0); /* Unique CSPRNG salts */

    char hash1[AUTH_HASH_HEX_MAX], hash2[AUTH_HASH_HEX_MAX];
    assert(authHashPassword("StrongPass1", salt1, hash1, sizeof(hash1)));
    assert(authHashPassword("StrongPass1", salt2, hash2, sizeof(hash2)));
    assert(strcmp(hash1, hash2) != 0); /* Different salts produce different hashes */
    assert(strcmp(hash1, "StrongPass1") != 0);

    assert(authVerifyPassword("StrongPass1", salt1, hash1) == true);
    assert(authVerifyPassword("WrongPass1", salt1, hash1) == false);
    assert(authVerifyPassword("strongpass1", salt1, hash1) == false);

    char tok1[AUTH_TOKEN_HEX_MAX], tok2[AUTH_TOKEN_HEX_MAX];
    assert(authGenerateSessionToken(tok1, sizeof(tok1)));
    assert(authGenerateSessionToken(tok2, sizeof(tok2)));
    assert(strcmp(tok1, tok2) != 0);

    char tok_hash1[AUTH_HASH_HEX_MAX], tok_hash2[AUTH_HASH_HEX_MAX];
    assert(authHashSessionToken(tok1, tok_hash1, sizeof(tok_hash1)));
    assert(authHashSessionToken(tok1, tok_hash2, sizeof(tok_hash2)));
    assert(strcmp(tok_hash1, tok_hash2) == 0);
    assert(strcmp(tok_hash1, tok1) != 0);

    printf("[PASS] auth: Windows CNG PBKDF2-HMAC-SHA256, unique salts, and CSPRNG tokens\n");
}

static void testRegistrationLoginSessionsAndLogout(void) {
    remove(AUTH_TEST_DB);
    MedMateApp app;
    assert(appInit(&app, AUTH_TEST_DB, 16) == DB_OK);

    /* Unauthenticated access blocked */
    HttpResponse r = callApi(&app, "GET", "/api/auth/me", "", "");
    assert(r.status_code == 401);
    httpResponseFree(&r);

    r = callApi(&app, "GET", "/api/dashboard", "", "");
    assert(r.status_code == 401);
    httpResponseFree(&r);

    /* Invalid email rejected */
    r = callApi(&app, "POST", "/api/auth/register",
                "{\"full_name\":\"Alice\",\"email\":\"not-an-email\",\"password\":\"Secure123\",\"confirm_password\":\"Secure123\"}",
                "");
    assert(r.status_code == 400);
    httpResponseFree(&r);

    /* Mismatched passwords rejected */
    r = callApi(&app, "POST", "/api/auth/register",
                "{\"full_name\":\"Alice\",\"email\":\"alice@example.com\",\"password\":\"Secure123\",\"confirm_password\":\"Other123\"}",
                "");
    assert(r.status_code == 400);
    httpResponseFree(&r);

    /* Weak password rejected */
    r = callApi(&app, "POST", "/api/auth/register",
                "{\"full_name\":\"Alice\",\"email\":\"alice@example.com\",\"password\":\"short\",\"confirm_password\":\"short\"}",
                "");
    assert(r.status_code == 400);
    httpResponseFree(&r);

    /* Valid registration (no hash/salt exposed in response!) */
    r = callApi(&app, "POST", "/api/auth/register",
                "{\"full_name\":\"Alice Carter\",\"email\":\"Alice@Example.com\",\"password\":\"Secure123\",\"confirm_password\":\"Secure123\"}",
                "");
    assert(r.status_code == 201);
    assert(strstr(r.body, "password_hash") == NULL);
    assert(strstr(r.body, "password_salt") == NULL);
    assert(strstr(r.body, "Secure123") == NULL);
    assert(strstr(r.body, "alice@example.com") != NULL);
    httpResponseFree(&r);

    /* Duplicate email rejected (case-insensitive) */
    r = callApi(&app, "POST", "/api/auth/register",
                "{\"full_name\":\"Alice Two\",\"email\":\"alice@example.com\",\"password\":\"Secure456\",\"confirm_password\":\"Secure456\"}",
                "");
    assert(r.status_code == 409);
    httpResponseFree(&r);

    /* Verify stored DB row is hashed, not plaintext */
    User db_user;
    assert(dbGetUserByEmail(&app.db, "alice@example.com", &db_user) == DB_OK);
    assert(strcmp(db_user.password_hash, "Secure123") != 0);
    assert(strlen(db_user.password_hash) == AUTH_HASH_BYTES * 2);
    assert(strlen(db_user.password_salt) == AUTH_SALT_BYTES * 2);

    /* Login with wrong password fails */
    r = callApi(&app, "POST", "/api/auth/login",
                "{\"email\":\"alice@example.com\",\"password\":\"WrongPass1\"}", "");
    assert(r.status_code == 401);
    httpResponseFree(&r);

    /* Login with valid credentials succeeds & sets HttpOnly cookie */
    r = callApi(&app, "POST", "/api/auth/login",
                "{\"email\":\"alice@example.com\",\"password\":\"Secure123\"}", "");
    assert(r.status_code == 200);
    assert(strstr(r.set_cookie, "HttpOnly") != NULL);
    assert(strstr(r.body, "password_hash") == NULL);
    assert(strstr(r.body, "password_salt") == NULL);
    char token[AUTH_TOKEN_HEX_MAX] = {0};
    extractToken(r.body, token, sizeof(token));
    httpResponseFree(&r);

    /* /api/auth/me works with valid token */
    r = callApi(&app, "GET", "/api/auth/me", "", token);
    assert(r.status_code == 200);
    assert(strstr(r.body, "Alice Carter") != NULL);
    assert(strstr(r.body, "password_hash") == NULL);
    httpResponseFree(&r);

    /* Logout invalidates session */
    r = callApi(&app, "POST", "/api/auth/logout", "", token);
    assert(r.status_code == 200);
    assert(strstr(r.set_cookie, "Max-Age=0") != NULL);
    httpResponseFree(&r);

    r = callApi(&app, "GET", "/api/auth/me", "", token);
    assert(r.status_code == 401);
    httpResponseFree(&r);

    /* Expired session rejected */
    char expired_tok[AUTH_TOKEN_HEX_MAX], expired_hash[AUTH_HASH_HEX_MAX];
    assert(authGenerateSessionToken(expired_tok, sizeof(expired_tok)));
    assert(authHashSessionToken(expired_tok, expired_hash, sizeof(expired_hash)));
    long long past = (long long)time(NULL) - 10;
    assert(dbCreateSession(&app.db, expired_hash, db_user.user_id, past - 3600, past) == DB_OK);
    r = callApi(&app, "GET", "/api/auth/me", "", expired_tok);
    assert(r.status_code == 401);
    httpResponseFree(&r);

    appFree(&app);
    printf("[PASS] auth: register, validation, duplicate email, hashed DB, login, expiry, and logout\n");
}

static void testStrictUserDataIsolationAndLegacyMigration(void) {
    remove(AUTH_TEST_DB);

    /* Seed a pre-existing legacy medicine under user_id = 0 */
    {
        MedMateApp app;
        assert(appInit(&app, AUTH_TEST_DB, 16) == DB_OK);
        Medicine legacy = {900, "Legacy Demo Med", 5, "2027-01-01", "1 tab", "Pre-auth", NULL};
        assert(dbInsertMedicineForUser(&app.db, 0, &legacy) == DB_OK);

        /* Register & login User A (Alice) and User B (Bob) */
        HttpResponse r;
        r = callApi(&app, "POST", "/api/auth/register",
                    "{\"full_name\":\"Alice One\",\"email\":\"alice1@example.com\",\"password\":\"AlicePass1\",\"confirm_password\":\"AlicePass1\"}",
                    "");
        assert(r.status_code == 201);
        httpResponseFree(&r);

        r = callApi(&app, "POST", "/api/auth/register",
                    "{\"full_name\":\"Bob Two\",\"email\":\"bob2@example.com\",\"password\":\"BobPass123\",\"confirm_password\":\"BobPass123\"}",
                    "");
        assert(r.status_code == 201);
        httpResponseFree(&r);

        char alice_tok[AUTH_TOKEN_HEX_MAX] = {0};
        char bob_tok[AUTH_TOKEN_HEX_MAX] = {0};

        r = callApi(&app, "POST", "/api/auth/login",
                    "{\"email\":\"alice1@example.com\",\"password\":\"AlicePass1\"}", "");
        assert(r.status_code == 200);
        extractToken(r.body, alice_tok, sizeof(alice_tok));
        httpResponseFree(&r);

        r = callApi(&app, "POST", "/api/auth/login",
                    "{\"email\":\"bob2@example.com\",\"password\":\"BobPass123\"}", "");
        assert(r.status_code == 200);
        extractToken(r.body, bob_tok, sizeof(bob_tok));
        httpResponseFree(&r);

        /* Neither Alice nor Bob sees legacy user_id=0 medicine #900! */
        r = callApi(&app, "GET", "/api/medicines", "", alice_tok);
        assert(r.status_code == 200 && strstr(r.body, "\"count\":0") != NULL);
        httpResponseFree(&r);

        r = callApi(&app, "GET", "/api/medicines/900", "", alice_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        /* Alice adds medicine #1 and dose #1 */
        r = callApi(&app, "POST", "/api/medicines",
                    "{\"medicine_id\":1,\"medicine_name\":\"AliceSecretMed\",\"quantity\":10,\"expiry_date\":\"2027-08-01\",\"user_id\":999}",
                    alice_tok);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        r = callApi(&app, "POST", "/api/doses",
                    "{\"dose_id\":1,\"medicine_id\":1,\"scheduled_date_time\":\"2027-08-01 09:00\"}",
                    alice_tok);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        /* Bob adds medicine #2 and dose #2 */
        r = callApi(&app, "POST", "/api/medicines",
                    "{\"medicine_id\":2,\"medicine_name\":\"BobPrivateMed\",\"quantity\":20,\"expiry_date\":\"2027-09-01\"}",
                    bob_tok);
        assert(r.status_code == 201);
        httpResponseFree(&r);

        /* Verify Bob CANNOT see Alice's medicine, dose, reminder, dashboard count, or history */
        r = callApi(&app, "GET", "/api/medicines", "", bob_tok);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        assert(strstr(r.body, "BobPrivateMed") != NULL);
        assert(strstr(r.body, "AliceSecretMed") == NULL);
        httpResponseFree(&r);

        /* IDOR checks: Bob tries GET, PUT, DELETE on Alice's medicine #1 -> ALL 404 */
        r = callApi(&app, "GET", "/api/medicines/1", "", bob_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        r = callApi(&app, "PUT", "/api/medicines/1", "{\"quantity\":999}", bob_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        r = callApi(&app, "DELETE", "/api/medicines/1", "", bob_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        /* Bob tries scheduling a dose against Alice's medicine #1 -> 404 */
        r = callApi(&app, "POST", "/api/doses",
                    "{\"dose_id\":5,\"medicine_id\":1,\"scheduled_date_time\":\"2027-08-02 09:00\"}",
                    bob_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        /* Bob tries marking Alice's dose #1 as taken -> 404 */
        r = callApi(&app, "PUT", "/api/doses/1/taken", "{}", bob_tok);
        assert(r.status_code == 404);
        httpResponseFree(&r);

        /* Verify Alice's medicine #1 was untouched (still quantity 10!) */
        r = callApi(&app, "GET", "/api/medicines/1", "", alice_tok);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"quantity\":10") != NULL);
        assert(strstr(r.body, "AliceSecretMed") != NULL);
        httpResponseFree(&r);

        /* Verify Bob's dashboard counts only Bob's records */
        r = callApi(&app, "GET", "/api/dashboard", "", bob_tok);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"total_medicines\":1") != NULL);
        assert(strstr(r.body, "\"pending_doses\":0") != NULL);
        httpResponseFree(&r);

        appFree(&app);
    }

    /* Restart persistence: Alice's data stays isolated under Alice after reopening SQLite */
    {
        MedMateApp app;
        assert(appInit(&app, AUTH_TEST_DB, 16) == DB_OK);

        HttpResponse r = callApi(&app, "POST", "/api/auth/login",
                                 "{\"email\":\"alice1@example.com\",\"password\":\"AlicePass1\"}", "");
        assert(r.status_code == 200);
        char alice_tok[AUTH_TOKEN_HEX_MAX] = {0};
        extractToken(r.body, alice_tok, sizeof(alice_tok));
        httpResponseFree(&r);

        r = callApi(&app, "GET", "/api/medicines", "", alice_tok);
        assert(r.status_code == 200);
        assert(strstr(r.body, "\"count\":1") != NULL);
        assert(strstr(r.body, "AliceSecretMed") != NULL);
        assert(strstr(r.body, "BobPrivateMed") == NULL);
        assert(strstr(r.body, "Legacy Demo Med") == NULL);
        httpResponseFree(&r);

        appFree(&app);
    }

    remove(AUTH_TEST_DB);
    printf("[PASS] auth: strict multi-user isolation, IDOR blocking, legacy isolation, and restart persistence\n");
}

int main(void) {
    testCryptoPrimitives();
    testRegistrationLoginSessionsAndLogout();
    testStrictUserDataIsolationAndLegacyMigration();
    printf("All auth_test checks passed.\n");
    return 0;
}
