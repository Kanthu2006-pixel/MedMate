#include "json_utils.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- Safe Dynamic JSON Writer ---------------- */

static bool jsonBufEnsure(JsonBuf *buf, size_t extra) {
    if (buf == NULL || buf->error) {
        return false;
    }
    if (extra > (size_t)-1 - buf->len - 1) {
        buf->error = true;
        return false;
    }
    size_t needed = buf->len + extra + 1;
    if (needed <= buf->cap) {
        return true;
    }
    size_t new_cap = (buf->cap > 0) ? buf->cap * 2 : 256;
    while (new_cap < needed) {
        if (new_cap > (size_t)-1 / 2) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }
    char *grown = (char *)realloc(buf->data, new_cap);
    if (grown == NULL) {
        buf->error = true;
        return false;
    }
    buf->data = grown;
    buf->cap = new_cap;
    return true;
}

bool jsonBufInit(JsonBuf *buf, size_t initial_cap) {
    if (buf == NULL) {
        return false;
    }
    size_t cap = (initial_cap > 0) ? initial_cap : 256;
    buf->data = (char *)malloc(cap);
    if (buf->data == NULL) {
        buf->len = 0;
        buf->cap = 0;
        buf->error = true;
        return false;
    }
    buf->data[0] = '\0';
    buf->len = 0;
    buf->cap = cap;
    buf->error = false;
    return true;
}

void jsonBufFree(JsonBuf *buf) {
    if (buf == NULL) {
        return;
    }
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
    buf->error = false;
}

void jsonBufAppendRaw(JsonBuf *buf, const char *str) {
    if (str == NULL) {
        return;
    }
    size_t slen = strlen(str);
    if (!jsonBufEnsure(buf, slen)) {
        return;
    }
    memcpy(buf->data + buf->len, str, slen);
    buf->len += slen;
    buf->data[buf->len] = '\0';
}

void jsonBufAppendChar(JsonBuf *buf, char ch) {
    if (!jsonBufEnsure(buf, 1)) {
        return;
    }
    buf->data[buf->len++] = ch;
    buf->data[buf->len] = '\0';
}

void jsonBufAppendInt(JsonBuf *buf, long long value) {
    char tmp[32];
    size_t pos = 0;
    unsigned long long mag;

    if (value < 0) {
        tmp[pos++] = '-';
        mag = (unsigned long long)(-(value + 1)) + 1ULL;
    } else {
        mag = (unsigned long long)value;
    }

    char digits[24];
    size_t dcount = 0;
    do {
        digits[dcount++] = (char)('0' + (mag % 10ULL));
        mag /= 10ULL;
    } while (mag > 0);

    while (dcount > 0) {
        tmp[pos++] = digits[--dcount];
    }
    tmp[pos] = '\0';
    jsonBufAppendRaw(buf, tmp);
}

void jsonBufAppendBool(JsonBuf *buf, bool value) {
    jsonBufAppendRaw(buf, value ? "true" : "false");
}

void jsonBufAppendNull(JsonBuf *buf) {
    jsonBufAppendRaw(buf, "null");
}

void jsonBufAppendString(JsonBuf *buf, const char *str) {
    if (str == NULL) {
        jsonBufAppendNull(buf);
        return;
    }
    jsonBufAppendChar(buf, '"');
    for (const unsigned char *p = (const unsigned char *)str; *p != '\0'; p++) {
        switch (*p) {
            case '"':
                jsonBufAppendRaw(buf, "\\\"");
                break;
            case '\\':
                jsonBufAppendRaw(buf, "\\\\");
                break;
            case '\b':
                jsonBufAppendRaw(buf, "\\b");
                break;
            case '\f':
                jsonBufAppendRaw(buf, "\\f");
                break;
            case '\n':
                jsonBufAppendRaw(buf, "\\n");
                break;
            case '\r':
                jsonBufAppendRaw(buf, "\\r");
                break;
            case '\t':
                jsonBufAppendRaw(buf, "\\t");
                break;
            default:
                if (*p < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", (unsigned int)*p);
                    jsonBufAppendRaw(buf, esc);
                } else {
                    jsonBufAppendChar(buf, (char)*p);
                }
                break;
        }
    }
    jsonBufAppendChar(buf, '"');
}

void jsonBufAppendKey(JsonBuf *buf, const char *key) {
    jsonBufAppendString(buf, key);
    jsonBufAppendChar(buf, ':');
}

void jsonBufAppendKeyString(JsonBuf *buf, const char *key, const char *value) {
    jsonBufAppendKey(buf, key);
    jsonBufAppendString(buf, value);
}

void jsonBufAppendKeyInt(JsonBuf *buf, const char *key, long long value) {
    jsonBufAppendKey(buf, key);
    jsonBufAppendInt(buf, value);
}

void jsonBufAppendKeyBool(JsonBuf *buf, const char *key, bool value) {
    jsonBufAppendKey(buf, key);
    jsonBufAppendBool(buf, value);
}

/* ---------------- Strict JSON Object Parser ---------------- */

typedef struct JsonParser {
    const char *src;
    size_t pos;
    char *err;
    size_t err_size;
} JsonParser;

static void setParseError(JsonParser *p, const char *msg) {
    if (p->err != NULL && p->err_size > 0 && p->err[0] == '\0') {
        snprintf(p->err, p->err_size, "%s", msg);
    }
}

static void skipWhitespace(JsonParser *p) {
    while (p->src[p->pos] != '\0' &&
           (p->src[p->pos] == ' ' || p->src[p->pos] == '\t' ||
            p->src[p->pos] == '\r' || p->src[p->pos] == '\n')) {
        p->pos++;
    }
}

static int hexDigitValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static char *parseJsonString(JsonParser *p) {
    if (p->src[p->pos] != '"') {
        setParseError(p, "Expected string");
        return NULL;
    }
    p->pos++; /* skip opening '"' */

    JsonBuf out;
    if (!jsonBufInit(&out, 64)) {
        setParseError(p, "Out of memory");
        return NULL;
    }

    while (p->src[p->pos] != '\0') {
        unsigned char c = (unsigned char)p->src[p->pos++];
        if (c == '"') {
            return out.data;
        }
        if (c < 0x20) {
            setParseError(p, "Unescaped control character in JSON string");
            jsonBufFree(&out);
            return NULL;
        }
        if (c == '\\') {
            char esc = p->src[p->pos++];
            switch (esc) {
                case '"':  jsonBufAppendChar(&out, '"'); break;
                case '\\': jsonBufAppendChar(&out, '\\'); break;
                case '/':  jsonBufAppendChar(&out, '/'); break;
                case 'b':  jsonBufAppendChar(&out, '\b'); break;
                case 'f':  jsonBufAppendChar(&out, '\f'); break;
                case 'n':  jsonBufAppendChar(&out, '\n'); break;
                case 'r':  jsonBufAppendChar(&out, '\r'); break;
                case 't':  jsonBufAppendChar(&out, '\t'); break;
                case 'u': {
                    unsigned int code = 0;
                    for (int i = 0; i < 4; i++) {
                        int hv = hexDigitValue(p->src[p->pos++]);
                        if (hv < 0) {
                            setParseError(p, "Invalid unicode escape sequence");
                            jsonBufFree(&out);
                            return NULL;
                        }
                        code = (code << 4) | (unsigned int)hv;
                    }
                    if (code <= 0x7F) {
                        jsonBufAppendChar(&out, (char)code);
                    } else if (code <= 0x7FF) {
                        jsonBufAppendChar(&out, (char)(0xC0 | (code >> 6)));
                        jsonBufAppendChar(&out, (char)(0x80 | (code & 0x3F)));
                    } else {
                        jsonBufAppendChar(&out, (char)(0xE0 | (code >> 12)));
                        jsonBufAppendChar(&out, (char)(0x80 | ((code >> 6) & 0x3F)));
                        jsonBufAppendChar(&out, (char)(0x80 | (code & 0x3F)));
                    }
                    break;
                }
                default:
                    setParseError(p, "Invalid escape character in JSON string");
                    jsonBufFree(&out);
                    return NULL;
            }
        } else {
            jsonBufAppendChar(&out, (char)c);
        }

        if (out.error) {
            setParseError(p, "Out of memory");
            jsonBufFree(&out);
            return NULL;
        }
    }

    setParseError(p, "Unterminated JSON string");
    jsonBufFree(&out);
    return NULL;
}

static bool parseNumberField(JsonParser *p, JsonField *field);

static bool skipNestedValue(JsonParser *p, int depth) {
    if (depth > 32) {
        setParseError(p, "JSON nesting too deep");
        return false;
    }
    skipWhitespace(p);
    char c = p->src[p->pos];
    if (c == '"') {
        char *tmp = parseJsonString(p);
        if (tmp == NULL) return false;
        free(tmp);
        return true;
    }
    if (c == '{') {
        p->pos++;
        skipWhitespace(p);
        if (p->src[p->pos] == '}') {
            p->pos++;
            return true;
        }
        while (true) {
            skipWhitespace(p);
            char *k = parseJsonString(p);
            if (k == NULL) return false;
            free(k);
            skipWhitespace(p);
            if (p->src[p->pos] != ':') {
                setParseError(p, "Expected ':' in nested object");
                return false;
            }
            p->pos++;
            if (!skipNestedValue(p, depth + 1)) return false;
            skipWhitespace(p);
            if (p->src[p->pos] == ',') {
                p->pos++;
                continue;
            }
            if (p->src[p->pos] == '}') {
                p->pos++;
                return true;
            }
            setParseError(p, "Expected ',' or '}' in nested object");
            return false;
        }
    }
    if (c == '[') {
        p->pos++;
        skipWhitespace(p);
        if (p->src[p->pos] == ']') {
            p->pos++;
            return true;
        }
        while (true) {
            if (!skipNestedValue(p, depth + 1)) return false;
            skipWhitespace(p);
            if (p->src[p->pos] == ',') {
                p->pos++;
                continue;
            }
            if (p->src[p->pos] == ']') {
                p->pos++;
                return true;
            }
            setParseError(p, "Expected ',' or ']' in nested array");
            return false;
        }
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        JsonField dummy;
        return parseNumberField(p, &dummy);
    }
    if (strncmp(p->src + p->pos, "true", 4) == 0) {
        p->pos += 4;
        return true;
    }
    if (strncmp(p->src + p->pos, "false", 5) == 0) {
        p->pos += 5;
        return true;
    }
    if (strncmp(p->src + p->pos, "null", 4) == 0) {
        p->pos += 4;
        return true;
    }
    setParseError(p, "Unexpected token in JSON");
    return false;
}

static bool addObjectField(JsonObject *obj, JsonField field) {
    if (obj->count >= obj->cap) {
        size_t new_cap = (obj->cap > 0) ? obj->cap * 2 : 8;
        JsonField *grown = (JsonField *)realloc(obj->fields, sizeof(JsonField) * new_cap);
        if (grown == NULL) {
            return false;
        }
        obj->fields = grown;
        obj->cap = new_cap;
    }
    obj->fields[obj->count++] = field;
    return true;
}

static bool parseNumberField(JsonParser *p, JsonField *field) {
    const char *start = p->src + p->pos;
    bool is_float = false;

    if (p->src[p->pos] == '-') {
        p->pos++;
    }
    if (p->src[p->pos] == '0') {
        p->pos++;
    } else if (isdigit((unsigned char)p->src[p->pos])) {
        while (isdigit((unsigned char)p->src[p->pos])) {
            p->pos++;
        }
    } else {
        setParseError(p, "Invalid number in JSON");
        return false;
    }

    if (p->src[p->pos] == '.') {
        is_float = true;
        p->pos++;
        if (!isdigit((unsigned char)p->src[p->pos])) {
            setParseError(p, "Invalid fractional number in JSON");
            return false;
        }
        while (isdigit((unsigned char)p->src[p->pos])) {
            p->pos++;
        }
    }

    if (p->src[p->pos] == 'e' || p->src[p->pos] == 'E') {
        is_float = true;
        p->pos++;
        if (p->src[p->pos] == '+' || p->src[p->pos] == '-') {
            p->pos++;
        }
        if (!isdigit((unsigned char)p->src[p->pos])) {
            setParseError(p, "Invalid exponent in JSON number");
            return false;
        }
        while (isdigit((unsigned char)p->src[p->pos])) {
            p->pos++;
        }
    }

    if (is_float) {
        field->type = JSON_FLOAT;
        return true;
    }

    size_t len = (size_t)((p->src + p->pos) - start);
    if (len == 0 || len >= 32) {
        setParseError(p, "Integer out of range in JSON");
        return false;
    }
    char num_buf[32];
    memcpy(num_buf, start, len);
    num_buf[len] = '\0';

    errno = 0;
    char *endptr = NULL;
    long long val = strtoll(num_buf, &endptr, 10);
    if (errno == ERANGE || endptr == NULL || *endptr != '\0') {
        setParseError(p, "Integer out of range in JSON");
        return false;
    }
    field->type = JSON_INT;
    field->int_val = val;
    return true;
}

bool jsonParseObject(const char *input, JsonObject *out_obj, char *err_buf, size_t err_size) {
    if (out_obj == NULL) {
        return false;
    }
    out_obj->fields = NULL;
    out_obj->count = 0;
    out_obj->cap = 0;
    if (err_buf != NULL && err_size > 0) {
        err_buf[0] = '\0';
    }
    if (input == NULL) {
        if (err_buf != NULL && err_size > 0) {
            snprintf(err_buf, err_size, "Empty JSON body");
        }
        return false;
    }

    JsonParser parser = {input, 0, err_buf, err_size};
    skipWhitespace(&parser);

    if (parser.src[parser.pos] != '{') {
        setParseError(&parser, "Expected JSON object starting with '{'");
        return false;
    }
    parser.pos++;
    skipWhitespace(&parser);

    if (parser.src[parser.pos] == '}') {
        parser.pos++;
        skipWhitespace(&parser);
        if (parser.src[parser.pos] != '\0') {
            setParseError(&parser, "Unexpected trailing data after JSON object");
            return false;
        }
        return true;
    }

    while (true) {
        skipWhitespace(&parser);
        char *key = parseJsonString(&parser);
        if (key == NULL) {
            jsonFreeObject(out_obj);
            return false;
        }

        skipWhitespace(&parser);
        if (parser.src[parser.pos] != ':') {
            free(key);
            setParseError(&parser, "Expected ':' after JSON key");
            jsonFreeObject(out_obj);
            return false;
        }
        parser.pos++;
        skipWhitespace(&parser);

        JsonField field;
        field.key = key;
        field.type = JSON_NULL;
        field.str_val = NULL;
        field.int_val = 0;
        field.bool_val = false;

        char ch = parser.src[parser.pos];
        if (ch == '"') {
            field.str_val = parseJsonString(&parser);
            if (field.str_val == NULL) {
                free(key);
                jsonFreeObject(out_obj);
                return false;
            }
            field.type = JSON_STRING;
        } else if (ch == '-' || isdigit((unsigned char)ch)) {
            if (!parseNumberField(&parser, &field)) {
                free(key);
                jsonFreeObject(out_obj);
                return false;
            }
        } else if (strncmp(parser.src + parser.pos, "true", 4) == 0) {
            parser.pos += 4;
            field.type = JSON_BOOL;
            field.bool_val = true;
        } else if (strncmp(parser.src + parser.pos, "false", 5) == 0) {
            parser.pos += 5;
            field.type = JSON_BOOL;
            field.bool_val = false;
        } else if (strncmp(parser.src + parser.pos, "null", 4) == 0) {
            parser.pos += 4;
            field.type = JSON_NULL;
        } else if (ch == '{' || ch == '[') {
            if (!skipNestedValue(&parser, 1)) {
                free(key);
                jsonFreeObject(out_obj);
                return false;
            }
            field.type = JSON_OTHER;
        } else {
            free(key);
            setParseError(&parser, "Invalid value in JSON object");
            jsonFreeObject(out_obj);
            return false;
        }

        if (!addObjectField(out_obj, field)) {
            free(field.key);
            free(field.str_val);
            setParseError(&parser, "Out of memory");
            jsonFreeObject(out_obj);
            return false;
        }

        skipWhitespace(&parser);
        if (parser.src[parser.pos] == ',') {
            parser.pos++;
            continue;
        }
        if (parser.src[parser.pos] == '}') {
            parser.pos++;
            break;
        }
        setParseError(&parser, "Expected ',' or '}' in JSON object");
        jsonFreeObject(out_obj);
        return false;
    }

    skipWhitespace(&parser);
    if (parser.src[parser.pos] != '\0') {
        setParseError(&parser, "Unexpected trailing data after JSON object");
        jsonFreeObject(out_obj);
        return false;
    }
    return true;
}

void jsonFreeObject(JsonObject *obj) {
    if (obj == NULL) {
        return;
    }
    for (size_t i = 0; i < obj->count; i++) {
        free(obj->fields[i].key);
        free(obj->fields[i].str_val);
    }
    free(obj->fields);
    obj->fields = NULL;
    obj->count = 0;
    obj->cap = 0;
}

static const JsonField *findField(const JsonObject *obj, const char *key) {
    if (obj == NULL || key == NULL) {
        return NULL;
    }
    for (size_t i = obj->count; i > 0; i--) {
        if (strcmp(obj->fields[i - 1].key, key) == 0) {
            return &obj->fields[i - 1];
        }
    }
    return NULL;
}

bool jsonHasField(const JsonObject *obj, const char *key) {
    return findField(obj, key) != NULL;
}

bool jsonGetString(const JsonObject *obj,
                   const char *key,
                   char *out_buf,
                   size_t out_size,
                   bool *out_found) {
    if (out_found != NULL) {
        *out_found = false;
    }
    if (out_buf == NULL || out_size == 0) {
        return false;
    }
    out_buf[0] = '\0';

    const JsonField *f = findField(obj, key);
    if (f == NULL) {
        return true;
    }
    if (f->type == JSON_NULL) {
        if (out_found != NULL) {
            *out_found = true;
        }
        return true;
    }
    if (f->type != JSON_STRING || f->str_val == NULL) {
        return false;
    }
    snprintf(out_buf, out_size, "%s", f->str_val);
    if (out_found != NULL) {
        *out_found = true;
    }
    return true;
}

bool jsonGetInt(const JsonObject *obj,
                const char *key,
                int *out_val,
                bool *out_found) {
    if (out_found != NULL) {
        *out_found = false;
    }
    if (out_val == NULL) {
        return false;
    }

    const JsonField *f = findField(obj, key);
    if (f == NULL) {
        return true;
    }
    if (f->type != JSON_INT) {
        return false;
    }
    if (f->int_val < INT_MIN || f->int_val > INT_MAX) {
        return false;
    }
    *out_val = (int)f->int_val;
    if (out_found != NULL) {
        *out_found = true;
    }
    return true;
}
