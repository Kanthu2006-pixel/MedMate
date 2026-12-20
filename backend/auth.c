#include "auth.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* Minimal Windows CNG (bcrypt.dll) ABI definitions for MinGW.org GCC 6.3.0.
 * Avoids third-party dependencies and uses Microsoft's OS-maintained FIPS provider.
 */
typedef LONG NTSTATUS;
typedef PVOID BCRYPT_ALG_HANDLE;
typedef PVOID BCRYPT_HASH_HANDLE;
typedef PVOID BCRYPT_KEY_HANDLE;

#define BCRYPT_SUCCESS(status) (((NTSTATUS)(status)) >= 0)
#define BCRYPT_ALG_HANDLE_HMAC_FLAG 0x00000008UL
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 0x00000002UL

typedef NTSTATUS (WINAPI *PFN_BCryptOpenAlgorithmProvider)(
    BCRYPT_ALG_HANDLE *phAlgorithm,
    LPCWSTR pszAlgId,
    LPCWSTR pszImplementation,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptCloseAlgorithmProvider)(
    BCRYPT_ALG_HANDLE hAlgorithm,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptGenRandom)(
    BCRYPT_ALG_HANDLE hAlgorithm,
    PUCHAR pbBuffer,
    ULONG cbBuffer,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptDeriveKeyPBKDF2)(
    BCRYPT_ALG_HANDLE hPrf,
    PUCHAR pbPassword,
    ULONG cbPassword,
    PUCHAR pbSalt,
    ULONG cbSalt,
    ULONGLONG cIterations,
    PUCHAR pbDerivedKey,
    ULONG cbDerivedKey,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptCreateHash)(
    BCRYPT_ALG_HANDLE hAlgorithm,
    BCRYPT_HASH_HANDLE *phHash,
    PUCHAR pbHashObject,
    ULONG cbHashObject,
    PUCHAR pbSecret,
    ULONG cbSecret,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptHashData)(
    BCRYPT_HASH_HANDLE hHash,
    PUCHAR pbInput,
    ULONG cbInput,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptFinishHash)(
    BCRYPT_HASH_HANDLE hHash,
    PUCHAR pbOutput,
    ULONG cbOutput,
    ULONG dwFlags);

typedef NTSTATUS (WINAPI *PFN_BCryptDestroyHash)(
    BCRYPT_HASH_HANDLE hHash);

typedef struct CngApi {
    bool initialized;
    bool available;
    HMODULE module;
    PFN_BCryptOpenAlgorithmProvider openAlg;
    PFN_BCryptCloseAlgorithmProvider closeAlg;
    PFN_BCryptGenRandom genRandom;
    PFN_BCryptDeriveKeyPBKDF2 derivePbkdf2;
    PFN_BCryptCreateHash createHash;
    PFN_BCryptHashData hashData;
    PFN_BCryptFinishHash finishHash;
    PFN_BCryptDestroyHash destroyHash;
} CngApi;

static CngApi g_cng = {0};

static bool loadCng(void) {
    if (g_cng.initialized) {
        return g_cng.available;
    }
    g_cng.initialized = true;
    g_cng.available = false;

    HMODULE mod = LoadLibraryW(L"bcrypt.dll");
    if (mod == NULL) {
        return false;
    }

    g_cng.openAlg = (PFN_BCryptOpenAlgorithmProvider)(void (*)(void))GetProcAddress(mod, "BCryptOpenAlgorithmProvider");
    g_cng.closeAlg = (PFN_BCryptCloseAlgorithmProvider)(void (*)(void))GetProcAddress(mod, "BCryptCloseAlgorithmProvider");
    g_cng.genRandom = (PFN_BCryptGenRandom)(void (*)(void))GetProcAddress(mod, "BCryptGenRandom");
    g_cng.derivePbkdf2 = (PFN_BCryptDeriveKeyPBKDF2)(void (*)(void))GetProcAddress(mod, "BCryptDeriveKeyPBKDF2");
    g_cng.createHash = (PFN_BCryptCreateHash)(void (*)(void))GetProcAddress(mod, "BCryptCreateHash");
    g_cng.hashData = (PFN_BCryptHashData)(void (*)(void))GetProcAddress(mod, "BCryptHashData");
    g_cng.finishHash = (PFN_BCryptFinishHash)(void (*)(void))GetProcAddress(mod, "BCryptFinishHash");
    g_cng.destroyHash = (PFN_BCryptDestroyHash)(void (*)(void))GetProcAddress(mod, "BCryptDestroyHash");

    if (!g_cng.openAlg || !g_cng.closeAlg || !g_cng.genRandom || !g_cng.derivePbkdf2 ||
        !g_cng.createHash || !g_cng.hashData || !g_cng.finishHash || !g_cng.destroyHash) {
        FreeLibrary(mod);
        return false;
    }

    g_cng.module = mod;
    g_cng.available = true;
    return true;
}

#elif defined(MEDMATE_USE_OPENSSL)
#include <openssl/evp.h>
#include <openssl/rand.h>

#else

static bool loadCng(void) {
    return false;
}

#endif /* _WIN32 */

/* ---------------- Hex & Constant-Time Helpers ---------------- */

static void bytesToHex(const unsigned char *bytes, size_t len, char *out_hex) {
    static const char hex_digits[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out_hex[i * 2]     = hex_digits[(bytes[i] >> 4) & 0x0F];
        out_hex[i * 2 + 1] = hex_digits[bytes[i] & 0x0F];
    }
    out_hex[len * 2] = '\0';
}

static int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool hexToBytes(const char *hex, unsigned char *out_bytes, size_t expected_len) {
    if (hex == NULL || out_bytes == NULL) {
        return false;
    }
    if (strlen(hex) != expected_len * 2) {
        return false;
    }
    for (size_t i = 0; i < expected_len; i++) {
        int hi = hexNibble(hex[i * 2]);
        int lo = hexNibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        out_bytes[i] = (unsigned char)((hi << 4) | lo);
    }
    return true;
}

static bool constantTimeEqual(const char *a, const char *b, size_t len) {
    unsigned char diff = 0;
    for (size_t i = 0; i < len; i++) {
        diff |= (unsigned char)(a[i] ^ b[i]);
    }
    return diff == 0;
}

/* ---------------- Validation & Normalization ---------------- */

void authNormalizeEmail(const char *src, char *dest, size_t dest_size) {
    if (dest == NULL || dest_size == 0) {
        return;
    }
    dest[0] = '\0';
    if (src == NULL) {
        return;
    }

    const char *start = src;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    size_t len = strlen(start);
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        len--;
    }
    if (len >= dest_size) {
        len = dest_size - 1;
    }

    for (size_t i = 0; i < len; i++) {
        dest[i] = (char)tolower((unsigned char)start[i]);
    }
    dest[len] = '\0';
}

bool authIsValidFullName(const char *full_name) {
    if (full_name == NULL) {
        return false;
    }
    size_t non_space = 0;
    size_t len = strlen(full_name);
    if (len == 0 || len >= AUTH_FULL_NAME_MAX) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)full_name[i];
        if (c < 0x20) {
            return false;
        }
        if (!isspace(c)) {
            non_space++;
        }
    }
    return non_space >= 2;
}

bool authIsValidEmail(const char *email) {
    if (email == NULL) {
        return false;
    }
    size_t len = strlen(email);
    if (len < 5 || len >= AUTH_EMAIL_MAX) {
        return false;
    }

    const char *at = NULL;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)email[i];
        if (c <= 0x20 || c >= 0x7F) {
            return false;
        }
        if (c == '@') {
            if (at != NULL) {
                return false; /* More than one '@' */
            }
            at = email + i;
        }
    }

    if (at == NULL || at == email || at[1] == '\0') {
        return false;
    }

    const char *domain = at + 1;
    if (domain[0] == '.' || domain[strlen(domain) - 1] == '.') {
        return false;
    }

    const char *last_dot = strrchr(domain, '.');
    if (last_dot == NULL || last_dot == domain || strlen(last_dot + 1) < 2) {
        return false;
    }
    if (strstr(domain, "..") != NULL) {
        return false;
    }

    return true;
}

bool authIsValidPassword(const char *password, const char **out_error) {
    if (password == NULL) {
        if (out_error) *out_error = "Password is required.";
        return false;
    }
    size_t len = strlen(password);
    if (len < AUTH_PASSWORD_MIN) {
        if (out_error) *out_error = "Password must be at least 8 characters long.";
        return false;
    }
    if (len > AUTH_PASSWORD_MAX) {
        if (out_error) *out_error = "Password must be at most 128 characters long.";
        return false;
    }

    bool has_letter = false;
    bool has_digit = false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)password[i];
        if (isalpha(c)) has_letter = true;
        if (isdigit(c)) has_digit = true;
    }

    if (!has_letter || !has_digit) {
        if (out_error) *out_error = "Password must contain at least one letter and one number.";
        return false;
    }

    if (out_error) *out_error = NULL;
    return true;
}

/* ---------------- Cryptographic Primitives ---------------- */

bool authCryptoAvailable(void) {
#ifdef _WIN32
    return loadCng();
#elif defined(MEDMATE_USE_OPENSSL)
    return true;
#else
    return false;
#endif
}

bool authGenerateRandomBytes(unsigned char *out_buf, size_t len) {
#ifdef _WIN32
    if (out_buf == NULL || len == 0 || !loadCng()) {
        return false;
    }
    NTSTATUS status = g_cng.genRandom(NULL, out_buf, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    return BCRYPT_SUCCESS(status);
#elif defined(MEDMATE_USE_OPENSSL)
    if (out_buf == NULL || len == 0) {
        return false;
    }
    return RAND_bytes(out_buf, (int)len) == 1;
#else
    (void)out_buf;
    (void)len;
    return false;
#endif
}

bool authGenerateSaltHex(char *out_hex, size_t out_size) {
    if (out_hex == NULL || out_size < AUTH_SALT_HEX_MAX) {
        return false;
    }
    unsigned char salt[AUTH_SALT_BYTES];
    if (!authGenerateRandomBytes(salt, sizeof(salt))) {
        return false;
    }
    bytesToHex(salt, sizeof(salt), out_hex);
    return true;
}

bool authHashPassword(const char *password,
                      const char *salt_hex,
                      char *out_hash_hex,
                      size_t out_size) {
#ifdef _WIN32
    if (password == NULL || salt_hex == NULL || out_hash_hex == NULL ||
        out_size < AUTH_HASH_HEX_MAX || !loadCng()) {
        return false;
    }

    unsigned char salt[AUTH_SALT_BYTES];
    if (!hexToBytes(salt_hex, salt, sizeof(salt))) {
        return false;
    }

    BCRYPT_ALG_HANDLE alg = NULL;
    NTSTATUS status = g_cng.openAlg(&alg, L"SHA256", NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!BCRYPT_SUCCESS(status) || alg == NULL) {
        return false;
    }

    unsigned char derived[AUTH_HASH_BYTES];
    status = g_cng.derivePbkdf2(
        alg,
        (PUCHAR)password,
        (ULONG)strlen(password),
        salt,
        (ULONG)sizeof(salt),
        (ULONGLONG)AUTH_PBKDF2_ITERATIONS,
        derived,
        (ULONG)sizeof(derived),
        0
    );

    g_cng.closeAlg(alg, 0);

    if (!BCRYPT_SUCCESS(status)) {
        return false;
    }

    bytesToHex(derived, sizeof(derived), out_hash_hex);
    memset(derived, 0, sizeof(derived));
    return true;
#elif defined(MEDMATE_USE_OPENSSL)
    if (password == NULL || salt_hex == NULL || out_hash_hex == NULL ||
        out_size < AUTH_HASH_HEX_MAX) {
        return false;
    }
    unsigned char salt[AUTH_SALT_BYTES];
    if (!hexToBytes(salt_hex, salt, sizeof(salt))) {
        return false;
    }
    unsigned char derived[AUTH_HASH_BYTES];
    int ok = PKCS5_PBKDF2_HMAC(
        password,
        (int)strlen(password),
        salt,
        (int)sizeof(salt),
        AUTH_PBKDF2_ITERATIONS,
        EVP_sha256(),
        (int)sizeof(derived),
        derived
    );
    if (ok != 1) {
        return false;
    }
    bytesToHex(derived, sizeof(derived), out_hash_hex);
    memset(derived, 0, sizeof(derived));
    return true;
#else
    (void)password;
    (void)salt_hex;
    (void)out_hash_hex;
    (void)out_size;
    return false;
#endif
}

bool authVerifyPassword(const char *password,
                        const char *salt_hex,
                        const char *expected_hash_hex) {
    if (password == NULL || salt_hex == NULL || expected_hash_hex == NULL) {
        return false;
    }
    if (strlen(expected_hash_hex) != AUTH_HASH_BYTES * 2) {
        return false;
    }

    char computed_hex[AUTH_HASH_HEX_MAX];
    if (!authHashPassword(password, salt_hex, computed_hex, sizeof(computed_hex))) {
        return false;
    }

    bool match = constantTimeEqual(computed_hex, expected_hash_hex, AUTH_HASH_BYTES * 2);
    memset(computed_hex, 0, sizeof(computed_hex));
    return match;
}

bool authGenerateSessionToken(char *out_token_hex, size_t out_size) {
    if (out_token_hex == NULL || out_size < AUTH_TOKEN_HEX_MAX) {
        return false;
    }
    unsigned char raw[AUTH_TOKEN_BYTES];
    if (!authGenerateRandomBytes(raw, sizeof(raw))) {
        return false;
    }
    bytesToHex(raw, sizeof(raw), out_token_hex);
    memset(raw, 0, sizeof(raw));
    return true;
}

bool authHashSessionToken(const char *token,
                          char *out_hash_hex,
                          size_t out_size) {
#ifdef _WIN32
    if (token == NULL || token[0] == '\0' || out_hash_hex == NULL ||
        out_size < AUTH_HASH_HEX_MAX || !loadCng()) {
        return false;
    }

    BCRYPT_ALG_HANDLE alg = NULL;
    NTSTATUS status = g_cng.openAlg(&alg, L"SHA256", NULL, 0);
    if (!BCRYPT_SUCCESS(status) || alg == NULL) {
        return false;
    }

    BCRYPT_HASH_HANDLE hash = NULL;
    status = g_cng.createHash(alg, &hash, NULL, 0, NULL, 0, 0);
    if (!BCRYPT_SUCCESS(status) || hash == NULL) {
        g_cng.closeAlg(alg, 0);
        return false;
    }

    unsigned char digest[AUTH_HASH_BYTES];
    status = g_cng.hashData(hash, (PUCHAR)token, (ULONG)strlen(token), 0);
    if (BCRYPT_SUCCESS(status)) {
        status = g_cng.finishHash(hash, digest, (ULONG)sizeof(digest), 0);
    }

    g_cng.destroyHash(hash);
    g_cng.closeAlg(alg, 0);

    if (!BCRYPT_SUCCESS(status)) {
        return false;
    }

    bytesToHex(digest, sizeof(digest), out_hash_hex);
    memset(digest, 0, sizeof(digest));
    return true;
#elif defined(MEDMATE_USE_OPENSSL)
    if (token == NULL || token[0] == '\0' || out_hash_hex == NULL ||
        out_size < AUTH_HASH_HEX_MAX) {
        return false;
    }
    unsigned char digest[AUTH_HASH_BYTES];
    unsigned int digest_len = 0;
    int ok = EVP_Digest(token, strlen(token), digest, &digest_len, EVP_sha256(), NULL);
    if (ok != 1 || digest_len != AUTH_HASH_BYTES) {
        return false;
    }
    bytesToHex(digest, sizeof(digest), out_hash_hex);
    memset(digest, 0, sizeof(digest));
    return true;
#else
    (void)token;
    (void)out_hash_hex;
    (void)out_size;
    return false;
#endif
}
