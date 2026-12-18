#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "nm.h"
#include "sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// ---- small helpers ---------------------------------------------------------

void str_copy(char *dst, const char *src, size_t cap) {
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) {                               // do not cut a character in half
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
}
bool str_starts(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }

int parse_hhmm(const char *s) {
    int h = 0, m = 0, dh = 0, dm = 0;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9' && dh < 2) h = h * 10 + (*s++ - '0'), dh++;
    if (!dh) return -1;
    if (*s == ':' || *s == '.') {
        s++;
        while (*s >= '0' && *s <= '9' && dm < 2) m = m * 10 + (*s++ - '0'), dm++;
        if (dm != 2) return -1;
    }
    while (*s == ' ') s++;
    if ((s[0] == 'p' || s[0] == 'P') && (s[1] == 'm' || s[1] == 'M' || !s[1] || s[1] == '.')) { if (h < 12) h += 12; s += s[1] ? 2 : 1; }
    else if ((s[0] == 'a' || s[0] == 'A') && (s[1] == 'm' || s[1] == 'M' || !s[1] || s[1] == '.')) { if (h == 12) h = 0; s += s[1] ? 2 : 1; }
    while (*s == ' ' || *s == '.') s++;
    if (*s || h > 24 || m > 59 || (h == 24 && m)) return -1;
    return h * 60 + m;
}

// ---- time ------------------------------------------------------------------

When when_of(i64 t) {
    time_t tt = (time_t)t; struct tm tm;
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    return (When){ tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_wday };
}
i64 time_of(int y, int mo, int d, int h, int mi, int s) {
    struct tm tm = { 0 };
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
    tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s; tm.tm_isdst = -1;
    return (i64)mktime(&tm);
}
int day_key(i64 t) { When w = when_of(t); return w.y * 10000 + w.mo * 100 + w.d; }
i64 day_start_of(i64 t) { When w = when_of(t); return time_of(w.y, w.mo, w.d, 0, 0, 0); }

// ---- tasks -----------------------------------------------------------------

void model_defaults(Model *m) {
    memset(m, 0, sizeof *m);
    m->next_id = 1;
    m->s.who = WHO_MISIFUS;
    m->s.day_start = 8 * 60;
    m->s.day_end = 21 * 60 + 30;
    m->s.lead_days = 2;
    m->s.canvas_import = true;
    m->s.autostart = true;
}
Task *task_add(Model *m) {
    if (m->n >= TASKS_MAX) return 0;
    Task *t = &m->t[m->n++];
    memset(t, 0, sizeof *t);
    t->id = m->next_id++;
    t->witness_wait = 30;
    return t;
}
Task *task_find(Model *m, int id) {
    for (int i = 0; i < m->n; i++) if (m->t[i].id == id) return &m->t[i];
    return 0;
}
Task *task_by_source(Model *m, const char *source) {
    if (!source[0]) return 0;
    for (int i = 0; i < m->n; i++) if (!strcmp(m->t[i].source, source)) return &m->t[i];
    return 0;
}
void task_remove(Model *m, int id) {
    for (int i = 0; i < m->n; i++) if (m->t[i].id == id) {
        memmove(&m->t[i], &m->t[i + 1], sizeof(Task) * (size_t)(m->n - i - 1));
        m->n--;
        return;
    }
}

bool in_hours(const Settings *s, i64 now) {
    When w = when_of(now);
    int mins = w.h * 60 + w.mi;
    if (s->day_start == s->day_end) return true;
    if (s->day_start < s->day_end) return mins >= s->day_start && mins < s->day_end;
    return mins >= s->day_start || mins < s->day_end;       // hours that cross midnight
}
bool task_counts(const Model *m, const Task *t, i64 now) {
    if (t->state != ST_PENDING) return false;
    if (t->kind == KIND_TIME) return day_key(t->due) <= day_key(now);
    i64 from = day_start_of(t->due) - (i64)m->s.lead_days * 86400;
    return now >= from;
}
int pending_now(const Model *m, i64 now) {
    int n = 0;
    for (int i = 0; i < m->n; i++) n += task_counts(m, &m->t[i], now);
    return n;
}
bool should_block(const Model *m, i64 now) {
    return m->s.apps > 0 && now >= m->s.pause_until && in_hours(&m->s, now) && pending_now(m, now) > 0;
}

void task_finish(Model *m, Task *t, int how, i64 now) {
    if (t->state != ST_PENDING) return;
    t->state = ST_DONE; t->how = how; t->done_at = now;
    m->s.day_good = true;
}
void task_give_up(Model *m, Task *t, i64 now) {
    if (t->state != ST_PENDING) return;
    t->state = ST_GAVE_UP; t->how = HOW_NONE; t->done_at = now;
    m->s.day_bad = true;
}
void emergency_exit(Model *m, i64 now) {
    m->s.pause_until = now + 3600;
    m->s.day_bad = true;
    m->s.streak = 0;
}

void tick_rules(Model *m, i64 now) {
    for (int i = 0; i < m->n; i++) {
        Task *t = &m->t[i];
        if (t->state != ST_PENDING) continue;
        if (t->kind == KIND_TIME && t->timer_started && now >= t->timer_started + (i64)t->minutes * 60)
            task_finish(m, t, HOW_TIMER, t->timer_started + (i64)t->minutes * 60);
        else if (t->free == FREE_WITNESS && t->witness_asked && now >= t->witness_asked + (i64)t->witness_wait * 60)
            task_finish(m, t, HOW_WITNESS_LATE, now);
    }
}

int konami_feed(int step, int key) {
    static const int seq[KONAMI_DONE] = { KONAMI_UP, KONAMI_UP, KONAMI_DOWN, KONAMI_DOWN, KONAMI_LEFT,
                                          KONAMI_RIGHT, KONAMI_LEFT, KONAMI_RIGHT, KONAMI_B, KONAMI_A };
    if (step < 0 || step >= KONAMI_DONE) step = 0;
    if (key == seq[step]) return step + 1;
    if (key == KONAMI_UP) return step == 2 ? 2 : 1;      // up up up still counts as the first two
    return 0;
}

bool day_roll(Model *m, i64 now) {
    int today = day_key(now);
    if (!m->s.last_day) { m->s.last_day = today; return false; }
    if (today <= m->s.last_day) return false;
    // close the day (or days) that ended
    for (int i = 0; i < m->n; i++) {
        Task *t = &m->t[i];
        if (t->state != ST_PENDING) continue;
        if (t->kind == KIND_TIME && day_key(t->due) < today) {       // a focus block nobody did
            t->state = ST_GAVE_UP; t->done_at = now; m->s.day_bad = true;
        } else if (t->kind == KIND_DELIVER && day_key(t->due) < today) {
            m->s.day_bad = true;                                     // still owed, and late
        }
    }
    if (m->s.day_bad) m->s.streak = 0;
    else if (m->s.day_good) m->s.streak++;
    if (m->s.streak > m->s.best_streak) m->s.best_streak = m->s.streak;
    m->s.day_good = m->s.day_bad = false;
    m->s.last_day = today;
    // forget finished tasks after a couple of days
    for (int i = m->n - 1; i >= 0; i--) {
        Task *t = &m->t[i];
        if (t->state != ST_PENDING && day_key(t->done_at) < day_key(now - 2 * 86400)
            && (!t->source[0] || t->due < now - 3 * 86400)) task_remove(m, t->id);
    }
    if (m->s.streak >= 7 && !m->s.luna) { m->s.luna = true; return true; }
    return false;
}

// ---- saving ----------------------------------------------------------------

typedef struct { char *p; size_t n, cap; } Buf;
static void put_s(Buf *b, const char *s) {
    size_t l = strlen(s);
    if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2; b->p = realloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, l + 1); b->n += l;
}
static void kv_s(Buf *b, const char *k, const char *v) {
    put_s(b, k); put_s(b, "=");
    char tmp[8];
    for (const char *c = v; *c; c++) {
        if (*c == '\n') put_s(b, "\\n");
        else if (*c == '\r') put_s(b, "\\r");
        else if (*c == '\\') put_s(b, "\\\\");
        else { tmp[0] = *c; tmp[1] = 0; put_s(b, tmp); }
    }
    put_s(b, "\n");
}
static void kv_i(Buf *b, const char *k, i64 v) { char t[32]; snprintf(t, sizeof t, "%lld", (long long)v); kv_s(b, k, t); }

char *model_write(const Model *m) {
    Buf b = { 0 };
    const Settings *s = &m->s;
    put_s(&b, "# Not Meow. You can read this, but the app rewrites it.\n[settings]\n");
    kv_i(&b, "version", 1);
    kv_i(&b, "next_id", m->next_id);
    kv_i(&b, "who", s->who);
    kv_i(&b, "day_start", s->day_start); kv_i(&b, "day_end", s->day_end);
    kv_i(&b, "lead_days", s->lead_days);
    kv_s(&b, "canvas_url", s->canvas_url); kv_s(&b, "canvas_token", s->canvas_token);
    kv_s(&b, "ical_url", s->ical_url);
    kv_i(&b, "streak", s->streak); kv_i(&b, "best_streak", s->best_streak);
    kv_i(&b, "luna", s->luna); kv_i(&b, "luna_seen", s->luna_seen);
    kv_i(&b, "last_day", s->last_day);
    kv_i(&b, "day_good", s->day_good); kv_i(&b, "day_bad", s->day_bad);
    kv_i(&b, "lang", s->lang);
    kv_i(&b, "pause_until", s->pause_until);
    kv_i(&b, "canvas_import", s->canvas_import); kv_i(&b, "autostart", s->autostart);
    for (int i = 0; i < s->apps; i++) { put_s(&b, "[app]\n"); kv_s(&b, "id", s->app[i].id); kv_s(&b, "name", s->app[i].name); }
    for (int i = 0; i < s->witnesses; i++) { put_s(&b, "[witness]\n"); kv_s(&b, "name", s->witness[i].name); kv_s(&b, "secret", s->witness[i].secret); }
    for (int i = 0; i < m->n; i++) {
        const Task *t = &m->t[i];
        put_s(&b, "[task]\n");
        kv_i(&b, "id", t->id); kv_s(&b, "title", t->title);
        kv_i(&b, "kind", t->kind); kv_i(&b, "free", t->free);
        kv_i(&b, "state", t->state); kv_i(&b, "how", t->how);
        kv_i(&b, "created", t->created); kv_i(&b, "due", t->due); kv_i(&b, "done_at", t->done_at);
        kv_i(&b, "minutes", t->minutes); kv_i(&b, "timer_started", t->timer_started);
        kv_s(&b, "path", t->path);
        kv_i(&b, "canvas_course", t->canvas_course); kv_i(&b, "canvas_assignment", t->canvas_assignment);
        kv_i(&b, "witness", t->witness); kv_i(&b, "witness_wait", t->witness_wait); kv_i(&b, "witness_asked", t->witness_asked);
        kv_s(&b, "source", t->source);
    }
    return b.p;
}

static void unescape(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s == '\\' && s[1]) { s++; *o++ = *s == 'n' ? '\n' : *s == 'r' ? '\r' : *s; }
        else *o++ = *s;
    }
    *o = 0;
}
void model_read(Model *m, const char *text) {
    model_defaults(m);
    enum { SEC_NONE, SEC_SET, SEC_APP, SEC_WIT, SEC_TASK } sec = SEC_NONE;
    Settings *s = &m->s;
    Task *t = 0; AppRef *a = 0; Witness *w = 0;
    const char *p = text;
    int max_id = 0;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        char line[2048];
        if (l >= sizeof line) l = sizeof line - 1;
        memcpy(line, p, l); line[l] = 0;
        if (l && line[l - 1] == '\r') line[--l] = 0;
        p = e ? e + 1 : 0;
        if (!line[0] || line[0] == '#') continue;
        if (line[0] == '[') {
            t = 0; a = 0; w = 0;
            if (!strcmp(line, "[settings]")) sec = SEC_SET;
            else if (!strcmp(line, "[app]")) { sec = SEC_APP; if (s->apps < APPS_MAX) { a = &s->app[s->apps++]; memset(a, 0, sizeof *a); } }
            else if (!strcmp(line, "[witness]")) { sec = SEC_WIT; if (s->witnesses < WITNESS_MAX) { w = &s->witness[s->witnesses++]; memset(w, 0, sizeof *w); } }
            else if (!strcmp(line, "[task]")) { sec = SEC_TASK; if (m->n < TASKS_MAX) { t = &m->t[m->n++]; memset(t, 0, sizeof *t); t->witness_wait = 30; } }
            else sec = SEC_NONE;
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0; char *k = line, *v = eq + 1;
        unescape(v);
        long long n = strtoll(v, 0, 10);
        #define I(name, field) else if (!strcmp(k, name)) field = n
        #define S(name, field) else if (!strcmp(k, name)) str_copy(field, v, sizeof field)
        if (sec == SEC_SET) {
            if (0) {}
            I("next_id", m->next_id); I("who", s->who);
            I("day_start", s->day_start); I("day_end", s->day_end); I("lead_days", s->lead_days);
            S("canvas_url", s->canvas_url); S("canvas_token", s->canvas_token); S("ical_url", s->ical_url);
            I("streak", s->streak); I("best_streak", s->best_streak);
            I("luna", s->luna); I("luna_seen", s->luna_seen); I("last_day", s->last_day);
            I("day_good", s->day_good); I("day_bad", s->day_bad); I("lang", s->lang);
            I("pause_until", s->pause_until); I("canvas_import", s->canvas_import); I("autostart", s->autostart);
        } else if (sec == SEC_APP && a) {
            if (0) {} S("id", a->id); S("name", a->name);
        } else if (sec == SEC_WIT && w) {
            if (0) {} S("name", w->name); S("secret", w->secret);
        } else if (sec == SEC_TASK && t) {
            if (0) {}
            I("id", t->id); S("title", t->title); I("kind", t->kind); I("free", t->free);
            I("state", t->state); I("how", t->how);
            I("created", t->created); I("due", t->due); I("done_at", t->done_at);
            I("minutes", t->minutes); I("timer_started", t->timer_started);
            S("path", t->path);
            I("canvas_course", t->canvas_course); I("canvas_assignment", t->canvas_assignment);
            I("witness", t->witness); I("witness_wait", t->witness_wait); I("witness_asked", t->witness_asked);
            S("source", t->source);
            if (t->id > max_id) max_id = t->id;
        }
        #undef I
        #undef S
    }
    // repair whatever a hand edit may have broken
    if (m->next_id <= max_id) m->next_id = max_id + 1;
    if (s->who < 0 || s->who >= WHO_N || (s->who == WHO_LUNA && !s->luna)) s->who = WHO_MISIFUS;
    if (s->day_start < 0 || s->day_start > 1440) s->day_start = 480;
    if (s->day_end < 0 || s->day_end > 1440) s->day_end = 1290;
    if (s->lead_days < 0 || s->lead_days > 14) s->lead_days = 2;
    for (int i = 0; i < m->n; i++) {
        Task *x = &m->t[i];
        if (x->kind != KIND_TIME && x->kind != KIND_DELIVER) x->kind = KIND_DELIVER;
        if (x->free < 0 || x->free >= FREE_N) x->free = FREE_TIMER;
        if (x->kind == KIND_TIME) x->free = FREE_TIMER;
        if (x->minutes < 0 || x->minutes > 24 * 60) x->minutes = 25;
        if (x->witness < 0 || x->witness >= s->witnesses) x->witness = 0;
        if (x->witness_wait < 1 || x->witness_wait > 24 * 60) x->witness_wait = 30;
    }
}
