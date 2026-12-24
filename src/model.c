#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "nm.h"
#include "shop.h"
#include "notice.h"
#include "history.h"
#include "repeat.h"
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
    m->s.net_hours = 12;
    m->s.notice_min = 5;
    m->s.next_block = 1;
    m->s.canvas_import = true;
    m->s.autostart = true;
    m->s.view_ahead = 7;
    m->s.view_back = 1;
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
// ---- blocks ----------------------------------------------------------------

static bool block_on_day(const Block *b, When w) {
    if (b->date) return b->date == w.y * 10000 + w.mo * 100 + w.d;
    return (b->days >> w.wday) & 1;
}
int block_turn(const Block *b, i64 now, i64 *from, i64 *until) {
    if (b->end <= b->start || b->start < 0 || b->end > 1440) return PH_OUT;
    When w = when_of(now);
    if (!block_on_day(b, w)) return PH_OUT;
    i64 s = time_of(w.y, w.mo, w.d, b->start / 60, b->start % 60, 0);
    i64 e = b->end >= 1440 ? time_of(w.y, w.mo, w.d + 1, 0, 0, 0) : time_of(w.y, w.mo, w.d, b->end / 60, b->end % 60, 0);
    if (now < s || now >= e) return PH_OUT;
    if (b->rest <= 0 || b->work <= 0) { if (from) *from = s; if (until) *until = e; return PH_WORK; }
    i64 cyc = (i64)(b->work + b->rest) * 60, off = (now - s) % cyc, next;
    int ph;
    if (off < (i64)b->work * 60) { ph = PH_WORK; next = now - off + (i64)b->work * 60; }
    else { ph = PH_REST; next = now - off + cyc; }
    if (from) *from = ph == PH_WORK ? now - off : now - off + (i64)b->work * 60;
    if (until) *until = next < e ? next : e;
    return ph;
}
int block_phase(const Block *b, i64 now, i64 *until) { return block_turn(b, now, 0, until); }
bool block_ahead(const Block *b, i64 from, i64 to) {
    if (b->end <= b->start) return false;
    i64 noon = day_start_of(from) + 43200;
    for (int i = 0; i < 400 && noon - 43200 < to; i++, noon += 86400) {
        When w = when_of(noon);
        if (!block_on_day(b, w)) continue;
        i64 s = time_of(w.y, w.mo, w.d, b->start / 60, b->start % 60, 0);
        i64 e = b->end >= 1440 ? time_of(w.y, w.mo, w.d + 1, 0, 0, 0) : time_of(w.y, w.mo, w.d, b->end / 60, b->end % 60, 0);
        if (e > from && s < to) return true;
    }
    return false;
}
Block *block_find(const Settings *s, int id) {
    if (!id) return 0;
    for (int i = 0; i < s->blocks; i++) if (s->block[i].id == id) return (Block *)&s->block[i];
    return 0;
}
Block *block_add(Settings *s) {
    if (s->blocks >= BLOCKS_MAX) return 0;
    Block *b = &s->block[s->blocks++];
    memset(b, 0, sizeof *b);
    if (s->next_block < 1) s->next_block = 1;
    b->id = s->next_block++;
    b->start = 16 * 60; b->end = 19 * 60; b->work = 50; b->rest = 10;
    return b;
}
void block_remove(Model *m, int id) {
    for (int i = 0; i < m->n; i++) if (m->t[i].block == id) m->t[i].block = 0;
    for (int i = 0; i < m->repeats; i++) if (m->repeat[i].block == id) m->repeat[i].block = 0;
    for (int i = 0; i < m->s.blocks; i++) if (m->s.block[i].id == id) {
        memmove(&m->s.block[i], &m->s.block[i + 1], sizeof(Block) * (size_t)(m->s.blocks - i - 1));
        m->s.blocks--;
        return;
    }
}
void witness_remove(Model *m, int i) {
    if (i < 0 || i >= m->s.witnesses) return;
    memmove(&m->s.witness[i], &m->s.witness[i + 1], sizeof(Witness) * (size_t)(m->s.witnesses - i - 1)); m->s.witnesses--;
    for (int k = 0; k < m->n; k++) if (m->t[k].witness > i) m->t[k].witness--;
    for (int k = 0; k < m->repeats; k++) if (m->repeat[k].witness > i) m->repeat[k].witness--;
}
static bool block_has_pending(const Model *m, int id) {
    for (int i = 0; i < m->n; i++) if (m->t[i].block == id && m->t[i].state == ST_PENDING) return true;
    return false;
}
const Block *block_working(const Model *m, i64 now) {
    for (int i = 0; i < m->s.blocks; i++)
        if (block_phase(&m->s.block[i], now, 0) == PH_WORK && block_has_pending(m, m->s.block[i].id)) return &m->s.block[i];
    return 0;
}
const Block *block_resting(const Model *m, i64 now, i64 *until) {
    for (int i = 0; i < m->s.blocks; i++)
        if (block_phase(&m->s.block[i], now, until) == PH_REST && block_has_pending(m, m->s.block[i].id)) return &m->s.block[i];
    return 0;
}

// ---- when a task counts ----------------------------------------------------

static i64 task_end(const Task *t) {             // the moment it stops being on time
    return t->kind == KIND_TIME ? day_start_of(t->due + 86400) : t->due;
}
static i64 net_from(const Model *m, const Task *t) {
    if (t->kind == KIND_TIME) return day_start_of(t->due);
    return t->due - (i64)m->s.net_hours * 3600;
}
i64 task_from(const Model *m, const Task *t) {
    if (t->block && block_find(&m->s, t->block)) return 0;
    if (t->plan_at) return t->plan_at;
    return net_from(m, t);
}
bool task_counts(const Model *m, const Task *t, i64 now) {
    if (t->state != ST_PENDING) return false;
    const Block *b = block_find(&m->s, t->block);
    if (b) {
        if (block_phase(b, now, 0) == PH_WORK) return true;
        if (block_ahead(b, now, task_end(t))) return false;     // its turn is still coming
        return now >= net_from(m, t);                          // the block is over: the net catches it
    }
    if (t->plan_at) return now >= t->plan_at;
    return now >= net_from(m, t);
}
int pending_now(const Model *m, i64 now) {
    int n = 0;
    for (int i = 0; i < m->n; i++) n += task_counts(m, &m->t[i], now);
    return n;
}
// Your hours rule the cat, except in a block: a block is time you chose yourself.
bool should_block(const Model *m, i64 now) {
    if (!m->s.apps || now < m->s.pause_until) return false;
    if (block_working(m, now)) return true;
    return in_hours(&m->s, now) && pending_now(m, now) > 0;
}

// ---- the home list ----
static int days_between(i64 from, i64 to) {        // whole local days, rounding across DST
    double d = (double)(day_start_of(to) - day_start_of(from)) / 86400.0;
    return (int)(d < 0 ? d - 0.5 : d + 0.5);
}
bool view_choice_ok(int days) { return days == 0 || days == 1 || days == 7 || days == 30 || days == VIEW_ALL; }
int task_day(const Model *m, const Task *t, i64 now) {
    if (t->state != ST_PENDING) return days_between(now, t->done_at ? t->done_at : t->due);
    if (task_counts(m, t, now)) return 0;
    int d = t->plan_at ? days_between(now, t->plan_at) : -1;
    if (d < 0) d = days_between(now, t->due);
    return d < 0 ? 0 : d;
}
static bool view_shows(const Model *m, const Task *t, int d, i64 now) {
    const Settings *s = &m->s;
    if (t->state != ST_PENDING) return !s->view_hide_done && (s->view_back == VIEW_ALL || d >= -s->view_back);
    if (d == 0 || task_counts(m, t, now)) return true;
    return s->view_ahead == VIEW_ALL || d <= s->view_ahead;
}
// today, 1, 2, 3 ... then -1, -2 ...
static int day_rank(int d) { return d >= 0 ? d : 100000 - d; }
// inside a day: what counts first, then what is pending by when it is due, then what is done, newest first
static int in_day_rank(const Model *m, const Task *t, i64 now) { return task_counts(m, t, now) ? 0 : t->state == ST_PENDING ? 1 : 2; }
static bool before(const Model *m, int a, int b, const int *day, i64 now) {
    const Task *x = &m->t[a], *y = &m->t[b];
    int ra = day_rank(day[a]), rb = day_rank(day[b]);
    if (ra != rb) return ra < rb;
    int ia = in_day_rank(m, x, now), ib = in_day_rank(m, y, now);
    if (ia != ib) return ia < ib;
    if (ia == 2) return x->done_at > y->done_at;
    return x->due < y->due;
}
int task_view(const Model *m, i64 now, ViewRow *rows, int cap, int *hidden) {
    int day[TASKS_MAX], pick[TASKS_MAX], k = 0, gone = 0, n = 0;
    for (int i = 0; i < m->n; i++) {
        day[i] = task_day(m, &m->t[i], now);
        if (view_shows(m, &m->t[i], day[i], now)) pick[k++] = i; else gone++;
    }
    for (int a = 1; a < k; a++) {                  // insertion sort, stable
        int v = pick[a], z = a;
        while (z > 0 && before(m, v, pick[z - 1], day, now)) { pick[z] = pick[z - 1]; z--; }
        pick[z] = v;
    }
    int last = 1 << 30;
    for (int j = 0; j < k && n < cap; j++) {
        int d = day[pick[j]];
        int key = day_key(day_start_of(now) + (i64)d * 86400 + 12 * 3600);   // noon of that day: safe across DST
        if (d != last) { rows[n].day = key; rows[n].task = -1; n++; last = d; if (n >= cap) break; }
        rows[n].day = key; rows[n].task = pick[j]; n++;
    }
    if (hidden) *hidden = gone;
    return n;
}

static i64 timer_end(const Task *t) { return t->timer_started + (i64)t->minutes * 60; }
void task_finish(Model *m, Task *t, int how, i64 now) {
    if (t->state != ST_PENDING) return;
    t->state = ST_DONE; t->how = how; t->done_at = now;
    m->s.day_good = true;
    history_task(&m->s, t);
    coins_add(&m->s, coins_for(t), now);
    if (t->kind == KIND_TIME) {
        i64 from = t->timer_started ? t->timer_started : now - (i64)t->minutes * 60;
        focus_span(&m->s, from, now < from + (i64)t->minutes * 60 ? now : from + (i64)t->minutes * 60);
    }
}
void task_give_up(Model *m, Task *t, i64 now) {
    if (t->state != ST_PENDING) return;
    t->state = ST_GAVE_UP; t->how = HOW_NONE; t->done_at = now;
    m->s.day_bad = true;
    history_task(&m->s, t);
}
void emergency_exit(Model *m, i64 now) {
    m->s.pause_until = now + 3600;
    m->s.day_bad = true;
    m->s.turn_until = 0;                       // the turn it cut gives no croquetas
    m->s.streak = 0;
}

void tick_rules(Model *m, i64 now) {
    day_roll(m, now);
    clock_sync(&m->s, now);
    for (int i = 0; i < m->n; i++) {
        Task *t = &m->t[i];
        if (t->state != ST_PENDING) continue;
        if (t->kind == KIND_TIME && t->timer_started && now >= timer_end(t))
            task_finish(m, t, HOW_TIMER, timer_end(t));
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

static void close_day(Model *m, i64 now) {
    int today = day_key(now);
    if (!m->s.last_day) { m->s.last_day = today; return; }
    if (today <= m->s.last_day) return;
    // close the day (or days) that ended
    for (int i = 0; i < m->n; i++) {
        Task *t = &m->t[i];
        if (t->state != ST_PENDING) continue;
        if (t->kind == KIND_TIME && day_key(t->due) < today) {
            if (t->timer_started) continue;                          // still running: it counts the day it runs out
            // a focus block nobody did
            t->state = ST_GAVE_UP; t->done_at = now; m->s.day_bad = true;
            history_task(&m->s, t);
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
}
void day_roll(Model *m, i64 now) {
    history_open(&m->s, now);
    // timers that ran out on days before today, oldest first (the app was closed, or
    // it is just past midnight): each one is done on its own day, before that day closes
    for (;;) {
        Task *t = 0;
        for (int i = 0; i < m->n; i++) {
            Task *x = &m->t[i];
            if (x->state == ST_PENDING && x->kind == KIND_TIME && x->timer_started && day_key(timer_end(x)) < day_key(now)
                && (!t || timer_end(x) < timer_end(t))) t = x;
        }
        if (!t) break;
        int id = t->id; i64 end = timer_end(t);
        close_day(m, end);                       // the days before that one; it may move the tasks
        if ((t = task_find(m, id))) task_finish(m, t, HOW_TIMER, end);
    }
    close_day(m, now);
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
    kv_i(&b, "net_hours", s->net_hours); kv_i(&b, "next_block", s->next_block);
    kv_i(&b, "notice_min", s->notice_min); kv_i(&b, "notice_at", s->notice_at);
    kv_s(&b, "canvas_url", s->canvas_url); kv_s(&b, "canvas_token", s->canvas_token);
    kv_s(&b, "ical_url", s->ical_url);
    kv_i(&b, "streak", s->streak); kv_i(&b, "best_streak", s->best_streak);
    kv_i(&b, "luna", s->luna); kv_i(&b, "luna_seen", s->luna_seen);
    kv_i(&b, "last_day", s->last_day);
    kv_i(&b, "day_good", s->day_good); kv_i(&b, "day_bad", s->day_bad);
    kv_i(&b, "lang", s->lang);
    kv_i(&b, "pause_until", s->pause_until);
    kv_i(&b, "canvas_import", s->canvas_import); kv_i(&b, "autostart", s->autostart);
    kv_i(&b, "view_ahead", s->view_ahead); kv_i(&b, "view_back", s->view_back); kv_i(&b, "view_hide_done", s->view_hide_done);
    kv_i(&b, "update_ask", s->update_ask); kv_i(&b, "update_checked", s->update_checked);
    kv_i(&b, "coins", s->coins); kv_i(&b, "coins_today", s->coins_today); kv_i(&b, "coins_day", s->coins_day);
    kv_i(&b, "owned", s->owned); kv_i(&b, "wear", s->wear); kv_i(&b, "bed", s->bed); kv_i(&b, "turn_until", s->turn_until); kv_i(&b, "turn_work", s->turn_work);
    kv_s(&b, "my_name", s->my_name); kv_s(&b, "token", s->token); kv_s(&b, "group_code", s->group_code); kv_s(&b, "group_name", s->group_name);
    kv_s(&b, "week", s->week); kv_i(&b, "week_minutes", s->week_minutes); kv_i(&b, "week_sent", s->week_sent);
    kv_s(&b, "prev_week", s->prev_week); kv_i(&b, "prev_minutes", s->prev_minutes); kv_i(&b, "prev_sent", s->prev_sent);
    kv_i(&b, "focus_secs", s->focus_secs);
    for (int i = 0; i < s->spans; i++) { char v[48]; snprintf(v, sizeof v, "%lld %lld", (long long)s->span[i].from, (long long)s->span[i].to); kv_s(&b, "span", v); }
    for (int i = 0; i < OWED_MAX && s->owed[i][0]; i++) kv_s(&b, "owed", s->owed[i]);
    kv_s(&b, "bet_week", s->bet_week); kv_i(&b, "bet", s->bet); kv_i(&b, "bet_goal", s->bet_goal);
    kv_i(&b, "hist_from", s->hist_from); kv_i(&b, "hist_told", s->hist_told);
    for (int i = 0; i < s->hists; i++) { char v[64]; history_line(&s->hist[i], v, sizeof v); kv_s(&b, "hist", v); }
    for (int i = 0; i < s->apps; i++) { put_s(&b, "[app]\n"); kv_s(&b, "id", s->app[i].id); kv_s(&b, "name", s->app[i].name); }
    for (int i = 0; i < s->blocks; i++) {
        const Block *k = &s->block[i];
        put_s(&b, "[block]\n");
        kv_i(&b, "id", k->id); kv_s(&b, "name", k->name);
        kv_i(&b, "days", k->days); kv_i(&b, "date", k->date);
        kv_i(&b, "start", k->start); kv_i(&b, "end", k->end);
        kv_i(&b, "work", k->work); kv_i(&b, "rest", k->rest);
    }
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
        kv_i(&b, "plan_at", t->plan_at); kv_i(&b, "block", t->block);
        kv_i(&b, "repeat", t->repeat); kv_i(&b, "by_rule", t->by_rule);
    }
    for (int i = 0; i < m->repeats; i++) {
        const Repeat *r = &m->repeat[i];
        put_s(&b, "[repeat]\n");
        kv_i(&b, "id", r->id); kv_s(&b, "title", r->title);
        kv_i(&b, "kind", r->kind); kv_i(&b, "free", r->free);
        kv_i(&b, "minutes", r->minutes); kv_i(&b, "due", r->due); kv_s(&b, "path", r->path);
        kv_i(&b, "witness", r->witness); kv_i(&b, "witness_wait", r->witness_wait);
        kv_i(&b, "plan", r->plan); kv_i(&b, "block", r->block);
        kv_i(&b, "days", r->days); kv_i(&b, "last", r->last);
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
    enum { SEC_NONE, SEC_SET, SEC_APP, SEC_WIT, SEC_TASK, SEC_BLOCK, SEC_REPEAT } sec = SEC_NONE;
    Settings *s = &m->s;
    Task *t = 0; AppRef *a = 0; Witness *w = 0; Block *bk = 0; Repeat *rp = 0;
    const char *p = text;
    int max_id = 0;
    bool has_hist = false;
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
            t = 0; a = 0; w = 0; bk = 0; rp = 0;
            if (!strcmp(line, "[settings]")) sec = SEC_SET;
            else if (!strcmp(line, "[app]")) { sec = SEC_APP; if (s->apps < APPS_MAX) { a = &s->app[s->apps++]; memset(a, 0, sizeof *a); } }
            else if (!strcmp(line, "[witness]")) { sec = SEC_WIT; if (s->witnesses < WITNESS_MAX) { w = &s->witness[s->witnesses++]; memset(w, 0, sizeof *w); } }
            else if (!strcmp(line, "[block]")) { sec = SEC_BLOCK; if (s->blocks < BLOCKS_MAX) { bk = &s->block[s->blocks++]; memset(bk, 0, sizeof *bk); } }
            else if (!strcmp(line, "[task]")) { sec = SEC_TASK; if (m->n < TASKS_MAX) { t = &m->t[m->n++]; memset(t, 0, sizeof *t); t->witness_wait = 30; } }
            else if (!strcmp(line, "[repeat]")) { sec = SEC_REPEAT; if (m->repeats < REPEATS_MAX) { rp = &m->repeat[m->repeats++]; memset(rp, 0, sizeof *rp); rp->plan = -1; } }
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
            I("day_start", s->day_start); I("day_end", s->day_end); I("net_hours", s->net_hours); I("next_block", s->next_block);
            I("notice_min", s->notice_min); I("notice_at", s->notice_at);
            S("canvas_url", s->canvas_url); S("canvas_token", s->canvas_token); S("ical_url", s->ical_url);
            I("streak", s->streak); I("best_streak", s->best_streak);
            I("luna", s->luna); I("luna_seen", s->luna_seen); I("last_day", s->last_day);
            I("day_good", s->day_good); I("day_bad", s->day_bad); I("lang", s->lang);
            I("pause_until", s->pause_until); I("canvas_import", s->canvas_import); I("autostart", s->autostart);
            I("view_ahead", s->view_ahead); I("view_back", s->view_back); I("view_hide_done", s->view_hide_done);
            I("update_ask", s->update_ask); I("update_checked", s->update_checked);
            I("coins", s->coins); I("coins_today", s->coins_today); I("coins_day", s->coins_day);
            I("owned", s->owned); I("wear", s->wear); I("bed", s->bed); I("turn_until", s->turn_until); I("turn_work", s->turn_work);
            S("my_name", s->my_name); S("token", s->token); S("group_code", s->group_code); S("group_name", s->group_name);
            S("week", s->week); I("week_minutes", s->week_minutes); I("week_sent", s->week_sent);
            S("prev_week", s->prev_week); I("prev_minutes", s->prev_minutes); I("prev_sent", s->prev_sent);
            I("focus_secs", s->focus_secs);
            else if (!strcmp(k, "span")) { char *z = v; i64 from = strtoll(v, &z, 10); span_put(s, from, strtoll(z, 0, 10)); }
            else if (!strcmp(k, "owed")) { if (week_ok(v)) owed_put(s, v); }
            S("bet_week", s->bet_week); I("bet", s->bet); I("bet_goal", s->bet_goal);
            else if (!strcmp(k, "hist_from")) { s->hist_from = n > 0 && n <= 99991231 ? (int)n : 0; has_hist = true; }
            I("hist_told", s->hist_told);
            else if (!strcmp(k, "hist")) { history_read(s, v); has_hist = true; }
        } else if (sec == SEC_APP && a) {
            if (0) {} S("id", a->id); S("name", a->name);
        } else if (sec == SEC_BLOCK && bk) {
            if (0) {} I("id", bk->id); S("name", bk->name); I("days", bk->days); I("date", bk->date);
            I("start", bk->start); I("end", bk->end); I("work", bk->work); I("rest", bk->rest);
        } else if (sec == SEC_REPEAT && rp) {
            if (0) {} I("id", rp->id); S("title", rp->title); I("kind", rp->kind); I("free", rp->free);
            I("minutes", rp->minutes); I("due", rp->due); S("path", rp->path);
            I("witness", rp->witness); I("witness_wait", rp->witness_wait); I("plan", rp->plan); I("block", rp->block);
            I("days", rp->days); I("last", rp->last);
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
            I("plan_at", t->plan_at); I("block", t->block); I("repeat", t->repeat); I("by_rule", t->by_rule);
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
    if (s->net_hours < 1 || s->net_hours > 72) s->net_hours = 12;
    if (!notice_choice_ok(s->notice_min)) s->notice_min = 5;
    if (!view_choice_ok(s->view_ahead)) s->view_ahead = 7;
    if (!view_choice_ok(s->view_back)) s->view_back = 1;
    if (s->turn_work < 0 || s->turn_work > 1440) s->turn_work = 0;
    if (s->focus_secs < 0 || s->focus_secs > 59) s->focus_secs = 0;
    if (!week_ok(s->week)) { s->week[0] = 0; s->week_minutes = s->week_sent = 0; }
    if (!week_ok(s->prev_week) || strcmp(s->prev_week, s->week) >= 0) { s->prev_week[0] = 0; s->prev_minutes = s->prev_sent = 0; }
    if (s->week_minutes < 0 || s->week_minutes > 7 * 1440) s->week_minutes = 0;
    if (s->prev_minutes < 0 || s->prev_minutes > 7 * 1440) s->prev_minutes = 0;
    if (s->week_sent < 0 || s->week_sent > s->week_minutes) s->week_sent = 0;
    if (s->prev_sent < 0 || s->prev_sent > s->prev_minutes) s->prev_sent = 0;
    if (!week_ok(s->bet_week)) { s->bet_week[0] = 0; s->bet = s->bet_goal = 0; }
    for (int i = 0; i < s->blocks; i++) {
        Block *x = &s->block[i];
        if (x->id < 1) x->id = s->next_block > 0 ? s->next_block : 1;
        if (x->id >= s->next_block) s->next_block = x->id + 1;
        if (x->start < 0 || x->start > 1439) x->start = 16 * 60;
        if (x->end <= x->start || x->end > 1440) x->end = x->start + 60 > 1440 ? 1440 : x->start + 60;
        if (x->work < 5 || x->work > 240) x->work = 50;
        if (x->rest < 0 || x->rest > 120) x->rest = 10;
        x->days &= 0x7F;
    }
    if (s->next_block < 1) s->next_block = 1;
    for (int i = 0; i < m->n; i++) {
        Task *x = &m->t[i];
        if (x->kind != KIND_TIME && x->kind != KIND_DELIVER) x->kind = KIND_DELIVER;
        if (x->free < 0 || x->free >= FREE_N) x->free = FREE_TIMER;
        if (x->kind == KIND_TIME) x->free = FREE_TIMER;
        if (x->minutes < 0 || x->minutes > 24 * 60) x->minutes = 25;
        if (x->witness < 0 || x->witness >= s->witnesses) x->witness = 0;
        if (x->witness_wait < 1 || x->witness_wait > 24 * 60) x->witness_wait = 30;
        if (x->block && !block_find(s, x->block)) x->block = 0;
        if (x->plan_at < 0) x->plan_at = 0;
    }
    history_repair(m, !has_hist);
    repeats_repair(m);
}
