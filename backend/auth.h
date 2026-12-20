#ifndef MEDMATE_AUTH_H
#define MEDMATE_AUTH_H

#include <stdbool.h>
#include <stddef.h>

#define AUTH_FULL_NAME_MAX 81
#define AUTH_EMAIL_MAX 121
#define AUTH_PASSWORD_MIN 8
#define AUTH_PASSWORD_MAX 128
#define AUTH_SALT_BYTES 16
#define AUTH_SALT_HEX_MAX (AUTH_SALT_BYTES * 2 + 1)
#define AUTH_HASH_BYTES 32
#define AUTH_HASH_HEX_MAX (AUTH_HASH_BYTES * 2 + 1)
#define AUTH_TOKEN_BYTES 32
#define AUTH_TOKEN_HEX_MAX (AUTH_TOKEN_BYTES * 2 + 1)
#define AUTH_CREATED_AT_MAX 20
#define AUTH_PBKDF2_ITERATIONS 100000
#define AUTH_SESSION_TTL_SECONDS (24LL * 60LL * 60LL) /* 24 hours */

typedef struct User {
    int user_id;
    char full_name[AUTH_FULL_NAME_MAX];
    char email[AUTH_EMAIL_MAX];
    char password_hash[AUTH_HASH_HEX_MAX];
    char password_salt[AUTH_SALT_HEX_MAX];
    char created_at[AUTH_CREATED_AT_MAX];
} User;

/* Safe input normalization & validation. */
void authNormalizeEmail(const char *src, char *dest, size_t dest_size);
bool authIsValidFullName(const char *full_name);
bool authIsValidEmail(const char *email);
bool authIsValidPassword(const char *password, const char **out_error);

/* Cryptographically secure operations backed by Windows CNG (bcrypt.dll).
 * Fail closed if the OS cryptographic provider cannot be loaded.
 */
bool authCryptoAvailable(void);
bool authGenerateRandomBytes(unsigned char *out_buf, size_t len);
bool authGenerateSaltHex(char *out_hex, size_t out_size);
bool authHashPassword(const char *password,
                      const char *salt_hex,
                      char *out_hash_hex,
                      size_t out_size);
bool authVerifyPassword(const char *password,
                        const char *salt_hex,
                        const char *expected_hash_hex);
bool authGenerateSessionToken(char *out_token_hex, size_t out_size);
bool authHashSessionToken(const char *token,
                          char *out_hash_hex,
                          size_t out_size);

#endif /* MEDMATE_AUTH_H */
