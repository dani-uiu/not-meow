// What each day gave, and the summary of a week. See history.h.
#include "history.h"
#include "shop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static i64 noon_of(int key) { return time_of(key / 10000, key / 100 % 100, key % 100, 12, 0, 0); }
static bool day_ok(int key) { return key >= 19700102 && key <= 99991231 && day_key(noon_of(key)) == key; }
static int week_day(i64 now, int back, int i) {      // i: 0 Monday .. 6 Sunday
    When w = when_of(now);
    return day_key(time_of(w.y, w.mo, w.d - (w.wday + 6) % 7 - 7 * back + i, 12, 0, 0));
}

// The entry of a day, made when it is not there. When full, the oldest goes. Only
// room decides that, never the clock: one that is wrong for a moment loses nothing.
static HistDay *entry(Settings *s, int key) {
    int i = s->hists;
    while (i > 0 && s->hist[i - 1].day >= key) i--;
    if (i < s->hists && s->hist[i].day == key) return &s->hist[i];
    if (s->hists == HIST_MAX) {
        if (!i) return 0;
        memmove(s->hist, s->hist + 1, sizeof(HistDay) * (HIST_MAX - 1));
        s->hists--; i--;
    }
    memmove(&s->hist[i + 1], &s->hist[i], sizeof(HistDay) * (size_t)(s->hists - i));
    s->hists++;
    s->hist[i] = (HistDay){ .day = key };
    return &s->hist[i];
}
static void add(int *v, i64 n, int most) { i64 x = *v + n; *v = x < 0 ? 0 : x > most ? most : (int)x; }
#define SECS_MAX (25 * 3600)       // the longest day there is, when the clocks go back

void history_open(Settings *s, i64 now) {
    int today = day_key(now);
    if (!s->hist_from || s->hist_from > today) s->hist_from = today;
}
void history_focus(Settings *s, i64 from, i64 to) {
    if (from < 0 || to <= from || to - from > SPAN_KEEP) return;
    for (i64 a = from; a < to;) {
        When w = when_of(a);
        i64 b = time_of(w.y, w.mo, w.d + 1, 0, 0, 0);
        if (b <= a) b = a + 3600;                    // a day whose midnight the clocks skip
        if (b > to) b = to;
        i64 fresh = b - a;
        for (int i = 0; i < s->spans; i++) {
            i64 x = s->span[i].from > a ? s->span[i].from : a, z = s->span[i].to < b ? s->span[i].to : b;
            if (z > x) fresh -= z - x;
        }
        HistDay *d = fresh > 0 ? entry(s, day_key(a)) : 0;
        if (d) add(&d->secs, fresh, SECS_MAX);
        a = b;
    }
}
void history_coins(Settings *s, int n, i64 now) {
    HistDay *d = n > 0 ? entry(s, day_key(now)) : 0;
    if (d) add(&d->coins, n, 9999);
}
void history_task(Settings *s, const Task *t) {
    if (t->state == ST_PENDING || t->done_at <= 0) return;
    i64 when = t->done_at;
    // a focus block nobody did is closed the next time the app looks: it goes on the day it was for
    if (t->state == ST_GAVE_UP && t->kind == KIND_TIME && t->due > 0 && t->due < when) when = t->due;
    HistDay *d = entry(s, day_key(when));
    if (d) add(t->state == ST_DONE ? &d->done : &d->missed, 1, 9999);
}

void history_week(const Settings *s, i64 now, int back, Week *w) {
    memset(w, 0, sizeof *w);
    int today = day_key(now);
    for (int i = 0; i < 7; i++) {
        HistDay *d = &w->d[i];
        d->day = week_day(now, back, i);
        if (d->day > today) continue;                // noted with a clock that was ahead: not yet
        w->begun = i + 1;
        for (int k = 0; k < s->hists; k++) if (s->hist[k].day == d->day) *d = s->hist[k];
        w->secs += d->secs; w->done += d->done; w->missed += d->missed; w->coins += d->coins;
    }
    w->any = w->secs || w->done || w->missed || w->coins;
}
int history_back(const Settings *s, i64 now) {
    for (int back = HIST_WEEKS; back > 0; back--) {
        Week w; history_week(s, now, back, &w);
        if (w.any) return back;
    }
    return 0;
}
bool history_compare(const Settings *s, i64 now, int back, int *diff) {
    Week w, p; history_week(s, now, back, &w); history_week(s, now, back + 1, &p);
    if (!s->hist_from || s->hist_from > p.d[0].day) return false;
    int before = 0;
    for (int i = 0; i < w.begun; i++) before += p.d[i].secs;
    *diff = w.secs / 60 - before / 60;
    return true;
}
bool history_news(Settings *s, i64 now) {
    int last = week_day(now, 1, 0);
    if (s->hist_told == last || s->hist_told == week_day(now, 0, 0)) return false;    // the second: you flew west on a Monday
    if (!s->hist_from || s->hist_from >= week_day(now, 0, 0)) return false;           // it was not counting yet
    Week w; history_week(s, now, 1, &w);
    if (!w.any) return false;
    s->hist_told = last;
    return true;
}

void history_line(const HistDay *d, char *out, int cap) {
    snprintf(out, (size_t)cap, "%d %d %d %d %d", d->day, d->secs, d->done, d->missed, d->coins);
}
void history_read(Settings *s, const char *line) {
    long long v[5] = { 0 }; char *z = (char *)line;
    for (int i = 0; i < 5; i++) {
        const char *p = z; v[i] = strtoll(p, &z, 10);
        if (z == p) return;
    }
    if (v[0] < 0 || v[0] > 99991231 || !day_ok((int)v[0])) return;
    for (int i = 1; i < 5; i++) { int most = i == 1 ? SECS_MAX : 9999; if (v[i] < 0) v[i] = 0; if (v[i] > most) v[i] = most; }
    if (!v[1] && !v[2] && !v[3] && !v[4]) return;
    for (int i = 0; i < s->hists; i++) if (s->hist[i].day == v[0]) return;             // twice: the first one stays
    HistDay *d = entry(s, (int)v[0]);
    if (d) *d = (HistDay){ (int)v[0], (int)v[1], (int)v[2], (int)v[3], (int)v[4] };
}
void history_repair(Model *m, bool older) {
    Settings *s = &m->s;
    if (s->hist_from && !day_ok(s->hist_from)) s->hist_from = 0;
    if (s->hist_told && !day_ok(s->hist_told)) s->hist_told = 0;
    if (!older) return;
    // all an older file can tell: the tasks still in it, and what its last day gave
    for (int i = 0; i < m->n; i++) history_task(s, &m->t[i]);
    if (day_ok(s->coins_day) && s->coins_today > 0 && s->coins_today <= COINS_DAY_MAX) history_coins(s, s->coins_today, noon_of(s->coins_day));
}
