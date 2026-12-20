#ifndef MEDMATE_JSON_UTILS_H
#define MEDMATE_JSON_UTILS_H

#include <stdbool.h>
#include <stddef.h>

/* ---------------- Safe Dynamic JSON Writer ---------------- */

typedef struct JsonBuf {
    char *data;
    size_t len;
    size_t cap;
    bool error;
} JsonBuf;

bool jsonBufInit(JsonBuf *buf, size_t initial_cap);
void jsonBufFree(JsonBuf *buf);

void jsonBufAppendRaw(JsonBuf *buf, const char *str);
void jsonBufAppendChar(JsonBuf *buf, char ch);
void jsonBufAppendInt(JsonBuf *buf, long long value);
void jsonBufAppendBool(JsonBuf *buf, bool value);
void jsonBufAppendNull(JsonBuf *buf);
void jsonBufAppendString(JsonBuf *buf, const char *str);
void jsonBufAppendKey(JsonBuf *buf, const char *key);

/* Convenience key-value helpers (caller handles commas between fields). */
void jsonBufAppendKeyString(JsonBuf *buf, const char *key, const char *value);
void jsonBufAppendKeyInt(JsonBuf *buf, const char *key, long long value);
void jsonBufAppendKeyBool(JsonBuf *buf, const char *key, bool value);

/* ---------------- Strict JSON Object Parser ---------------- */

typedef enum JsonType {
    JSON_NULL = 0,
    JSON_BOOL,
    JSON_INT,
    JSON_FLOAT,
    JSON_STRING,
    JSON_OTHER
} JsonType;

typedef struct JsonField {
    char *key;
    JsonType type;
    char *str_val;
    long long int_val;
    bool bool_val;
} JsonField;

typedef struct JsonObject {
    JsonField *fields;
    size_t count;
    size_t cap;
} JsonObject;

bool jsonParseObject(const char *input, JsonObject *out_obj, char *err_buf, size_t err_size);
void jsonFreeObject(JsonObject *obj);

/* Field lookup helpers.
 * Return true if valid (either absent, or present with matching type).
 * Return false if present with a wrong type, overflow, or invalid args.
 */
bool jsonGetString(const JsonObject *obj,
                   const char *key,
                   char *out_buf,
                   size_t out_size,
                   bool *out_found);

bool jsonGetInt(const JsonObject *obj,
                const char *key,
                int *out_val,
                bool *out_found);

bool jsonHasField(const JsonObject *obj, const char *key);

#endif /* MEDMATE_JSON_UTILS_H */
