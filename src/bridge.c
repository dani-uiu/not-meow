// The bridge to the browser extension. See bridge.h.
#include "bridge.h"
#include "json.h"
#include "update.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool should_block_sites(const Model *m, i64 now) {
    if (now < m->s.pause_until) return false;
    if (block_working(m, now)) return true;
    return in_hours(&m->s, now) && pending_now(m, now) > 0;
}

// ---- writing JSON ---------------------------------------------------------------------
typedef struct { char *p; int n, cap; } Out;
static void o_raw(Out *o, const char *s) {
    for (; *s; s++) { if (o->n + 1 < o->cap) o->p[o->n] = *s; o->n++; }
    if (o->cap) o->p[o->n < o->cap ? o->n : o->cap - 1] = 0;
}
static void o_str(Out *o, const char *s) {
    o_raw(o, "\"");
    char t[8];
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
        if (*c == '"' || *c == '\\') { t[0] = '\\'; t[1] = (char)*c; t[2] = 0; }
        else if (*c < 0x20) snprintf(t, sizeof t, "\\u%04x", *c);
        else { t[0] = (char)*c; t[1] = 0; }
        o_raw(o, t);
    }
    o_raw(o, "\"");
}
static void o_int(Out *o, long long v) { char t[32]; snprintf(t, sizeof t, "%lld", v); o_raw(o, t); }

static const char *who_name(int who) {
    static const char *n[] = { "misifus", "triki", "dami", "luna", "higgs", "molly", "felix", "pulga", "panpan", "biscuit" };
    return who >= 0 && who < (int)(sizeof n / sizeof *n) ? n[who] : "misifus";
}

int bridge_state(const Model *m, i64 now, int lang, char *out, int cap) {
    Out o = { out, 0, cap };
    int pending = pending_now(m, now);
    o_raw(&o, "{\"v\":1,\"at\":"); o_int(&o, now);
    o_raw(&o, ",\"bloquea\":"); o_raw(&o, should_block_sites(m, now) ? "true" : "false");
    o_raw(&o, ",\"pendientes\":"); o_int(&o, pending);
    o_raw(&o, ",\"en_horario\":"); o_raw(&o, in_hours(&m->s, now) ? "true" : "false");
    o_raw(&o, ",\"pausa_hasta\":"); o_int(&o, now < m->s.pause_until ? m->s.pause_until : 0);
    o_raw(&o, ",\"gato\":"); o_str(&o, who_name(m->s.who));
    o_raw(&o, ",\"idioma\":"); o_str(&o, lang == 2 ? "es" : "en");
    o_raw(&o, ",\"version\":"); o_str(&o, NM_VERSION);
    o_raw(&o, ",\"tareas\":[");
    // the tasks that count now, soonest first, three at most
    int shown = 0; bool used[TASKS_MAX] = { 0 };
    while (shown < 3) {
        int best = -1;
        for (int i = 0; i < m->n; i++)
            if (!used[i] && task_counts(m, &m->t[i], now) && (best < 0 || m->t[i].due < m->t[best].due)) best = i;
        if (best < 0) break;
        used[best] = true;
        if (shown++) o_raw(&o, ",");
        o_str(&o, m->t[best].title);
    }
    o_raw(&o, "]}");
    return o.n;
}

int bridge_manifest(const char *exe, bool firefox, char *out, int cap) {
    Out o = { out, 0, cap };
    o_raw(&o, "{\n  \"name\": \"" BRIDGE_NAME "\",\n  \"description\": \"Not Meow\",\n  \"path\": ");
    o_str(&o, exe);
    o_raw(&o, ",\n  \"type\": \"stdio\",\n");
    if (firefox) o_raw(&o, "  \"allowed_extensions\": [\"" BRIDGE_FIREFOX_ID "\"]\n}\n");
    else o_raw(&o, "  \"allowed_origins\": [\"chrome-extension://" BRIDGE_CHROME_ID "/\"]\n}\n");
    return o.n;
}

bool bridge_is_host_arg(const char *arg) {
    // Chrome passes its origin; Firefox passes the path of our manifest and then the extension id.
    return !strncmp(arg, "chrome-extension://", 19) || !strcmp(arg, BRIDGE_FIREFOX_ID)
        || (strstr(arg, BRIDGE_NAME) && strstr(arg, ".json"));
}

// ---- the host ---------------------------------------------------------------------------
int bridge_frame(const char *json, unsigned char *out, int cap) {
    int n = (int)strlen(json);
    if (n + 4 > cap) return 0;
    out[0] = (unsigned char)n; out[1] = (unsigned char)(n >> 8); out[2] = (unsigned char)(n >> 16); out[3] = (unsigned char)(n >> 24);
    memcpy(out + 4, json, (size_t)n);
    return n + 4;
}

int bridge_host_message(const char *state, i64 now, char *out, int cap) {
    JNode *j = state ? json_parse(state) : 0;
    i64 at = j ? json_int(j, "at", 0) : 0;
    int n;
    if (!j) n = snprintf(out, (size_t)cap, "{\"v\":1,\"app\":false,\"bloquea\":false}");
    else if (now - at > BRIDGE_STALE || at - now > BRIDGE_STALE)
        n = snprintf(out, (size_t)cap, "{\"v\":1,\"app\":false,\"bloquea\":false,\"visto\":%lld}", (long long)at);
    else {
        // the app's own state, with "app":true in front
        const char *body = strchr(state, '{');
        n = snprintf(out, (size_t)cap, "{\"app\":true,%s", body + 1);
        while (n > 0 && n < cap && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = 0;
    }
    json_free(j);
    return n;
}

int bridge_host(const char *dir, const BridgeIO *io, int max_rounds) {
    char state_path[800], seen_path[800], last[4096] = "", msg[4096];
    snprintf(state_path, sizeof state_path, "%s/" BRIDGE_STATE_FILE, dir);
    snprintf(seen_path, sizeof seen_path, "%s/" BRIDGE_SEEN_FILE, dir);
    i64 last_seen = 0;
    unsigned char frame[4200], junk[512];
    for (int round = 0; max_rounds <= 0 || round < max_rounds; round++) {
        i64 now = io->now();
        if (now - last_seen >= 30) {                      // so the app can say the extension is there
            char t[32]; int k = snprintf(t, sizeof t, "%lld\n", (long long)now);
            io->write_file(seen_path, t, (size_t)k);
            last_seen = now;
        }
        char *state = io->read_file(state_path, 0);
        int n = bridge_host_message(state, now, msg, sizeof msg);
        free(state);
        if (n > 0 && n < (int)sizeof msg && strcmp(msg, last)) {
            int f = bridge_frame(msg, frame, sizeof frame);
            if (!f || !io->write(io->ctx, frame, f)) return 0;
            strcpy(last, msg);
        }
        int w = io->wait(io->ctx, 500);
        if (w < 0) return 0;
        if (w > 0 && io->read(io->ctx, junk, sizeof junk) <= 0) return 0;   // we only listen for the goodbye
    }
    return 0;
}

// ---- the host on a Mac (and on Linux, for the tests) -------------------------------------
#ifndef _WIN32
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
static int px_wait(void *c, int ms) {
    (void)c;
    struct pollfd p = { .fd = 0, .events = POLLIN };
    int r = poll(&p, 1, ms);
    if (r < 0) return errno == EINTR ? 0 : -1;
    if (r == 0) return 0;
    return (p.revents & (POLLIN | POLLHUP | POLLERR)) ? 1 : 0;
}
static int px_read(void *c, void *b, int n) { (void)c; ssize_t r; do r = read(0, b, (size_t)n); while (r < 0 && errno == EINTR); return (int)r; }
static bool px_write(void *c, const void *b, int n) {
    (void)c;
    const char *p = b;
    while (n > 0) { ssize_t w = write(1, p, (size_t)n); if (w < 0 && errno == EINTR) continue; if (w <= 0) return false; p += w; n -= (int)w; }
    return true;
}
int bridge_host_stdio(const char *dir, i64 (*now)(void), char *(*read_file)(const char *, size_t *), bool (*write_file)(const char *, const char *, size_t)) {
    signal(SIGPIPE, SIG_IGN);
    BridgeIO io = { 0, px_wait, px_read, px_write, now, read_file, write_file };
    return bridge_host(dir, &io, 0);
}
#endif
