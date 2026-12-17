// The witness code: the same six digits an authenticator app shows (RFC 6238,
// SHA-1, 30 seconds). The witness keeps the secret in their phone; Not Meow
// keeps a copy to check what you type.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

void sha1(const uint8_t *data, size_t n, uint8_t out[20]);
void hmac_sha1(const uint8_t *key, size_t kn, const uint8_t *msg, size_t mn, uint8_t out[20]);
int base32_decode(const char *s, uint8_t *out, int cap);          // bytes written, -1 if not base32
void base32_encode(const uint8_t *in, int n, char *out, int cap);  // no padding
int totp_at(const uint8_t *key, int kn, int64_t unix_time);        // 0..999999
// Accepts the code for now, 30 seconds before or 30 seconds after.
bool totp_check(const char *secret_b32, const char *typed, int64_t now);
// otpauth:// link for the QR code. name is the witness's name.
void totp_link(const char *name, const char *secret_b32, char *out, int cap);
