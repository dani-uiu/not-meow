#include "update.h"
#include "json.h"
#include <stdio.h>
#include <string.h>

// ---- versions ------------------------------------------------------------------------
static const char *skip_v(const char *s) { return s && (*s == 'v' || *s == 'V') ? s + 1 : s ? s : ""; }
static long part(const char **s) {
    long v = 0; bool any = false;
    while (**s >= '0' && **s <= '9') { if (v < 100000000) v = v * 10 + (**s - '0'); (*s)++; any = true; }
    if (**s == '.') (*s)++;
    else if (**s) { while (**s) (*s)++; }       // "-beta" and the like end the number
    return any ? v : 0;
}
int version_cmp(const char *a, const char *b) {
    a = skip_v(a); b = skip_v(b);
    for (int i = 0; i < 4; i++) {
        long x = part(&a), y = part(&b);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}
bool version_same_series(const char *a, const char *b) {
    a = skip_v(a); b = skip_v(b);
    long a1 = part(&a), a2 = part(&a), b1 = part(&b), b2 = part(&b);
    return a1 == b1 && a2 == b2;
}

// ---- the answer from GitHub ---------------------------------------------------------------
static bool hex64(const char *s) {
    if (!s || strlen(s) != 64) return false;
    for (; *s; s++) if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f'))) return false;
    return true;
}
int update_read(int status, const char *body, const char *asset, const char *current, const char *files, UpdateInfo *out) {
    memset(out, 0, sizeof *out);
    if (status == 0) return UPD_NO_NET;
    if (status != 200 || !body) return UPD_ODD;
    JNode *j = json_parse(body);
    if (!j || j->type != J_OBJ) { json_free(j); return UPD_ODD; }
    const char *tag = json_str(j, "tag_name"), *page = json_str(j, "html_url");
    JNode *draft = json_get(j, "draft"), *pre = json_get(j, "prerelease");
    if (!tag || (draft && draft->type == J_TRUE) || (pre && pre->type == J_TRUE)) { json_free(j); return UPD_ODD; }
    str_copy(out->version, skip_v(tag), sizeof out->version);
    if (page && (!strncmp(page, UPDATE_PAGES, strlen(UPDATE_PAGES)) || strcmp(files, UPDATE_FILES))) str_copy(out->page, page, sizeof out->page);
    else str_copy(out->page, UPDATE_PAGES "latest", sizeof out->page);
    JNode *as = json_get(j, "assets");
    for (int i = 0; as && i < json_len(as); i++) {
        JNode *a = json_at(as, i);
        const char *name = json_str(a, "name"), *url = json_str(a, "browser_download_url"), *dig = json_str(a, "digest");
        if (!name || strcmp(name, asset) || !url) continue;
        if (strncmp(url, files, strlen(files))) continue;      // only files of this same project
        str_copy(out->file, url, sizeof out->file);
        if (dig && !strncmp(dig, "sha256:", 7) && hex64(dig + 7)) str_copy(out->sha256, dig + 7, sizeof out->sha256);
        out->size = json_int(a, "size", 0);
        break;
    }
    json_free(j);
    return version_cmp(out->version, current) > 0 ? UPD_NEWER : UPD_SAME;
}
bool update_installable(const UpdateInfo *u) { return u->file[0] && u->sha256[0]; }

bool update_matches(const UpdateInfo *u, const void *data, size_t len) {
    if (!data || !len || !u->sha256[0]) return false;
    if (u->size && (i64)len != u->size) return false;
    uint8_t h[32]; sha256(data, len, h);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    return !strcmp(hex, u->sha256);
}

// ---- SHA-256 (FIPS 180-4) ------------------------------------------------------------------
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};
static uint32_t ror(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void block256(uint32_t h[8], const uint8_t *p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = k + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}
void sha256(const void *data, size_t n, uint8_t out[32]) {
    const uint8_t *p = data;
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    size_t i = 0;
    for (; i + 64 <= n; i += 64) block256(h, p + i);
    uint8_t last[128] = { 0 };
    size_t r = n - i;
    if (r) memcpy(last, p + i, r);
    last[r] = 0x80;
    size_t L = r + 1 + 8 <= 64 ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (int k = 0; k < 8; k++) last[L - 1 - k] = (uint8_t)(bits >> (8 * k));
    block256(h, last);
    if (L == 128) block256(h, last + 64);
    for (int k = 0; k < 8; k++) { out[4 * k] = (uint8_t)(h[k] >> 24); out[4 * k + 1] = (uint8_t)(h[k] >> 16); out[4 * k + 2] = (uint8_t)(h[k] >> 8); out[4 * k + 3] = (uint8_t)h[k]; }
}
