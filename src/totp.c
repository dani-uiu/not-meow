#include "totp.h"
#include <stdio.h>
#include <string.h>

static uint32_t rol(uint32_t x, int n) { return x << n | x >> (32 - n); }
static void block(uint32_t h[5], const uint8_t *p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
void sha1(const uint8_t *data, size_t n, uint8_t out[20]) {
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t i = 0;
    for (; i + 64 <= n; i += 64) block(h, data + i);
    uint8_t last[128] = { 0 };
    size_t r = n - i;
    memcpy(last, data + i, r);
    last[r] = 0x80;
    size_t L = r + 1 + 8 <= 64 ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (int k = 0; k < 8; k++) last[L - 1 - k] = (uint8_t)(bits >> (8 * k));
    block(h, last);
    if (L == 128) block(h, last + 64);
    for (int k = 0; k < 5; k++) { out[4 * k] = h[k] >> 24; out[4 * k + 1] = h[k] >> 16; out[4 * k + 2] = h[k] >> 8; out[4 * k + 3] = h[k]; }
}
void hmac_sha1(const uint8_t *key, size_t kn, const uint8_t *msg, size_t mn, uint8_t out[20]) {
    uint8_t k[64] = { 0 }, inner[64 + 1024], outer[64 + 20], ih[20];
    if (kn > 64) { sha1(key, kn, k); kn = 20; } else memcpy(k, key, kn);
    if (mn > 1024) mn = 1024;
    for (int i = 0; i < 64; i++) { inner[i] = k[i] ^ 0x36; outer[i] = k[i] ^ 0x5C; }
    memcpy(inner + 64, msg, mn);
    sha1(inner, 64 + mn, ih);
    memcpy(outer + 64, ih, 20);
    sha1(outer, 84, out);
}

static const char B32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
int base32_decode(const char *s, uint8_t *out, int cap) {
    uint32_t acc = 0; int bits = 0, n = 0;
    for (; *s; s++) {
        char c = *s;
        if (c == ' ' || c == '-' || c == '=') continue;
        if (c >= 'a' && c <= 'z') c -= 32;
        const char *p = strchr(B32, c);
        if (!p || !c) return -1;
        acc = acc << 5 | (uint32_t)(p - B32); bits += 5;
        if (bits >= 8) { if (n >= cap) return -1; out[n++] = (uint8_t)(acc >> (bits - 8)); bits -= 8; }
    }
    return n;
}
void base32_encode(const uint8_t *in, int n, char *out, int cap) {
    uint32_t acc = 0; int bits = 0, o = 0;
    for (int i = 0; i < n; i++) {
        acc = acc << 8 | in[i]; bits += 8;
        while (bits >= 5 && o < cap - 1) { out[o++] = B32[(acc >> (bits - 5)) & 31]; bits -= 5; }
    }
    if (bits > 0 && o < cap - 1) out[o++] = B32[(acc << (5 - bits)) & 31];
    out[o] = 0;
}
int totp_at(const uint8_t *key, int kn, int64_t t) {
    uint64_t step = (uint64_t)(t / 30);
    uint8_t msg[8], mac[20];
    for (int i = 7; i >= 0; i--) { msg[i] = (uint8_t)step; step >>= 8; }
    hmac_sha1(key, (size_t)kn, msg, 8, mac);
    int off = mac[19] & 15;
    uint32_t v = (uint32_t)(mac[off] & 0x7F) << 24 | (uint32_t)mac[off + 1] << 16 | (uint32_t)mac[off + 2] << 8 | mac[off + 3];
    return (int)(v % 1000000);
}
bool totp_check(const char *secret, const char *typed, int64_t now) {
    uint8_t key[64]; int kn = base32_decode(secret, key, sizeof key);
    if (kn <= 0) return false;
    int code = 0, digits = 0;
    for (const char *p = typed; *p; p++) {
        if (*p >= '0' && *p <= '9') { code = code * 10 + (*p - '0'); digits++; }
        else if (*p != ' ' && *p != '-') return false;
    }
    if (digits != 6) return false;
    for (int d = -1; d <= 1; d++) if (totp_at(key, kn, now + d * 30) == code) return true;
    return false;
}
static void enc(const char *s, char *o, int cap) {
    int n = 0;
    for (; *s && n < cap - 4; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_') o[n++] = (char)c;
        else n += snprintf(o + n, (size_t)(cap - n), "%%%02X", c);
    }
    o[n] = 0;
}
void totp_link(const char *name, const char *secret, char *out, int cap) {
    char en[200]; enc(name, en, sizeof en);
    snprintf(out, (size_t)cap, "otpauth://totp/Not%%20Meow:%s?secret=%s&issuer=Not%%20Meow&algorithm=SHA1&digits=6&period=30", en, secret);
}
