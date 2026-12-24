#include "shop.h"
#include <stdio.h>
#include <string.h>

// Prices and streaks as in tools/accesorios.py (the sheet Daniel approved on Dec 19, 2026).
static const Item items[IT_N] = {
    [ACC_MONO] = { "Moño", "Bow", 60, 0 },
    [ACC_FLOR] = { "Flor", "Flower", 50, 0 },
    [ACC_GORRITO] = { "Gorrito", "Beanie", 90, 0 },
    [ACC_COPA] = { "Sombrero de copa", "Top hat", 160, 0 },
    [ACC_FIESTA] = { "Gorro de fiesta", "Party hat", 80, 0 },
    [ACC_BOINA] = { "Boina", "Beret", 110, 0 },
    [ACC_LENTES] = { "Lentes", "Glasses", 120, 0 },
    [ACC_SOL] = { "Lentes de sol", "Sunglasses", 140, 0 },
    [ACC_COLLAR] = { "Collar", "Collar", 70, 0 },
    [ACC_BUFANDA] = { "Bufanda", "Scarf", 100, 0 },
    [ACC_CORBATIN] = { "Corbatín", "Bow tie", 80, 0 },
    [ACC_MEDALLA] = { "Medalla", "Medal", 0, 7 },
    [ACC_BIRRETE] = { "Birrete", "Graduation cap", 0, 30 },
    [ACC_MAGO] = { "Sombrero de mago", "Wizard hat", 0, 60 },
    [ACC_CORONA] = { "Corona", "Crown", 0, 100 },
    [IT_BED0 + BED_CAJA] = { "Caja", "Box", 200, 0 },
    [IT_BED0 + BED_COJIN] = { "Cojín", "Cushion", 260, 0 },
    [IT_BED0 + BED_CANASTA] = { "Canasta", "Basket", 320, 0 },
    [IT_BED0 + BED_COBIJA] = { "Cobijita", "Blanket", 240, 0 },
};
const Item *shop_item(int it) { return it >= 0 && it < IT_N ? &items[it] : 0; }
bool item_is_bed(int it) { return it >= IT_BED0 && it < IT_N; }

int coins_for(const Task *t) {
    if (t->state != ST_DONE) return 0;
    if (t->kind == KIND_TIME) { int c = t->minutes / 5; return c < 1 ? 1 : c > COINS_TIMER_MAX ? COINS_TIMER_MAX : c; }
    switch (t->how) {
    case HOW_FILE: case HOW_CANVAS: case HOW_COMMIT: case HOW_WITNESS: return 10;
    case HOW_BY_HAND:     // made and ticked off right away gives nothing, unless it came from Canvas or the calendar
        if (!t->source[0] && t->done_at - t->created < COINS_FRESH_SECS) return 0;
        return 3;
    default: return 0;            // the witness never answered: it freed itself, nobody saw it done
    }
}
int bet_max(const Settings *s) { int m = s->coins / 2; return m > BET_MAX ? BET_MAX : m; }
int coins_add(Settings *s, int n, i64 now) {
    int today = day_key(now);
    if (today > s->coins_day) { s->coins_day = today; s->coins_today = 0; }   // never back to a day before: that would reset the limit
    if (n > COINS_DAY_MAX - s->coins_today) n = COINS_DAY_MAX - s->coins_today;
    if (n <= 0) return 0;
    s->coins += n; s->coins_today += n;
    return n;
}
static void turn_focus(Settings *s) { focus_span(s, s->turn_until - (i64)s->turn_work * 60, s->turn_until); }
int coins_turns(Model *m, i64 now) {
    Settings *s = &m->s;
    const Block *b = now >= s->pause_until ? block_working(m, now) : 0;
    if (b) {
        i64 from = 0, u = 0;
        if (block_turn(b, now, &from, &u) == PH_WORK) {
            if (s->turn_until && now >= s->turn_until) turn_focus(s);   // another block took over right when that turn ended
            if (from < s->pause_until) from = s->pause_until;           // the cat came back in the middle of it
            s->turn_until = u; s->turn_work = (int)((u - from) / 60);
        }
        return 0;
    }
    if (s->turn_until && now >= s->turn_until) {
        turn_focus(s);
        s->turn_until = 0;
        return coins_add(s, COINS_TURN, now);
    }
    return 0;
}

void iso_week(i64 now, char out[10]) {
    When w = when_of(now);
    int wd = (w.wday + 6) % 7;                               // Monday 0
    When th = when_of(time_of(w.y, w.mo, w.d, 12, 0, 0) + (i64)(3 - wd) * 86400);   // that week's Thursday
    i64 jan1 = time_of(th.y, 1, 1, 12, 0, 0), thu = time_of(th.y, th.mo, th.d, 12, 0, 0);
    int yday = (int)((thu - jan1 + 43200) / 86400);
    int wn = yday / 7 + 1, yr = th.y % 10000;
    snprintf(out, 10, "%04d-W%02d", yr < 0 ? 0 : yr, wn < 1 ? 1 : wn > 53 ? 53 : wn);
}
bool week_ok(const char *wk) {                               // so that comparing the text compares the weeks
    if (strlen(wk) != 8 || wk[4] != '-' || wk[5] != 'W') return false;
    for (int i = 0; i < 8; i++) if (i != 4 && i != 5 && (wk[i] < '0' || wk[i] > '9')) return false;
    return true;
}

#define SPAN_KEEP (7 * 86400)      // older ones cannot meet a new one (a timer lasts a day at most)
i64 span_put(Settings *s, i64 from, i64 to) {
    if (from < 0 || to <= from || to - from > SPAN_KEEP) return 0;
    i64 fresh = to - from, a = from, z = to;
    int k = 0;
    for (int i = 0; i < s->spans; i++) {
        Span p = s->span[i];
        if (p.to < from || p.from > to) { if (p.to >= to - SPAN_KEEP) s->span[k++] = p; continue; }
        fresh -= (p.to < to ? p.to : to) - (p.from > from ? p.from : from);
        if (p.from < a) a = p.from;
        if (p.to > z) z = p.to;
    }
    s->spans = k;
    if (k == SPANS_MAX) {                                    // full: the oldest goes
        if (a < s->span[0].from) return fresh;
        memmove(s->span, s->span + 1, sizeof(Span) * (size_t)(k - 1));
        k = --s->spans;
    }
    while (k > 0 && s->span[k - 1].from > a) { s->span[k] = s->span[k - 1]; k--; }
    s->span[k] = (Span){ a, z }; s->spans++;
    return fresh;
}
static void week_open(Settings *s, const char *wk) {
    str_copy(s->prev_week, s->week, sizeof s->prev_week); s->prev_minutes = s->week_minutes; s->prev_sent = s->week_sent;
    str_copy(s->week, wk, sizeof s->week); s->week_minutes = s->week_sent = 0;
}
// Time that crosses Monday's midnight goes whole to the week where it ends. One
// that ends right at midnight is still Sunday's.
void focus_span(Settings *s, i64 from, i64 to) {
    i64 secs = span_put(s, from, to) + s->focus_secs;
    int mins = (int)(secs / 60); s->focus_secs = (int)(secs % 60);
    char wk[10]; iso_week(to - 1, wk);
    if (strcmp(wk, s->week) > 0) week_open(s, wk);
    if (!strcmp(wk, s->week)) s->week_minutes += mins;
    else if (!strcmp(wk, s->prev_week)) s->prev_minutes += mins;   // found out late
}
void clock_sync(Settings *s, i64 now) {
    char wk[10]; iso_week(now, wk);
    int c = strcmp(s->week, wk);
    if (c < 0) week_open(s, wk);
    else if (c > 0) {
        bool back = !strcmp(s->prev_week, wk);
        str_copy(s->week, wk, sizeof s->week);
        s->week_minutes = back ? s->prev_minutes : 0; s->week_sent = back ? s->prev_sent : 0;
        s->prev_week[0] = 0; s->prev_minutes = s->prev_sent = 0;
    }
    int today = day_key(now);
    if (s->coins_day > today) s->coins_day = today;          // what it gave still counts
    while (s->spans && s->span[s->spans - 1].to > now) s->spans--;
}
int focus_this_week(const Settings *s, i64 now) { char wk[10]; iso_week(now, wk); return strcmp(s->week, wk) ? 0 : s->week_minutes; }
bool focus_prev_unsent(const Settings *s) { return s->prev_week[0] && s->prev_minutes > s->prev_sent; }
bool focus_unsent(const Settings *s) { return focus_prev_unsent(s) || s->week_minutes > s->week_sent; }
void focus_to_send(const Settings *s, char wk[10], int *minutes) {
    bool prev = focus_prev_unsent(s);
    str_copy(wk, prev ? s->prev_week : s->week, 10);
    *minutes = prev ? s->prev_minutes : s->week_minutes;
}
bool focus_answer(Settings *s, const char *wk, int minutes, int status) {
    if (!strcmp(wk, s->prev_week)) {
        if (status == 200) s->prev_sent = minutes;
        else if (status == 400) s->prev_sent = s->prev_minutes;   // closed: it does not take them any more
        else return false;
        return true;
    }
    if (status == 200 && !strcmp(wk, s->week)) s->week_sent = minutes;
    return false;
}

void owed_put(Settings *s, const char *wk) {
    int n = 0;
    while (n < OWED_MAX && s->owed[n][0]) if (!strcmp(s->owed[n++], wk)) return;
    if (n == OWED_MAX) { memmove(s->owed[0], s->owed[1], sizeof s->owed - sizeof s->owed[0]); n--; }
    str_copy(s->owed[n], wk, sizeof s->owed[n]);
}
void bet_placed(Settings *s, const char *wk, int bet, int goal) {
    if (s->bet_week[0] && strcmp(s->bet_week, wk)) owed_put(s, s->bet_week);
    str_copy(s->bet_week, wk, sizeof s->bet_week); s->bet = bet; s->bet_goal = goal;
}
const char *bet_oldest(const Settings *s) { return s->owed[0][0] ? s->owed[0] : s->bet_week; }
bool bet_due(const Settings *s, i64 now) {
    const char *b = bet_oldest(s); char wk[10]; iso_week(now, wk);
    return b[0] && strcmp(b, wk) < 0 && !focus_prev_unsent(s);
}
void bet_collected(Settings *s, const char *wk) {
    if (!strcmp(s->bet_week, wk)) { s->bet_week[0] = 0; s->bet = s->bet_goal = 0; }
    int k = 0;
    for (int i = 0; i < OWED_MAX; i++) if (s->owed[i][0] && strcmp(s->owed[i], wk)) { if (k != i) memcpy(s->owed[k], s->owed[i], sizeof s->owed[k]); k++; }
    for (; k < OWED_MAX; k++) s->owed[k][0] = 0;
}
void bets_forget(Settings *s) { memset(s->owed, 0, sizeof s->owed); s->bet_week[0] = 0; s->bet = s->bet_goal = 0; }

bool item_owned(const Settings *s, int it) {
    const Item *i = shop_item(it);
    if (!i) return false;
    if (i->streak) return s->best_streak >= i->streak;
    return (s->owned >> it) & 1;
}
int shop_buy(Settings *s, int it) {
    const Item *i = shop_item(it);
    if (!i) return BUY_SHORT;
    if (item_owned(s, it)) return BUY_HAVE;
    if (i->streak) return BUY_STREAK;
    if (s->coins < i->price) return BUY_SHORT;
    s->coins -= i->price; s->owned |= 1u << it;
    return BUY_OK;
}
bool shop_wear(Settings *s, int it) {
    if (!item_owned(s, it)) return false;
    if (item_is_bed(it)) { int v = it - IT_BED0 + 1; s->bed = s->bed == v ? 0 : v; }
    else { int v = it + 1; s->wear = s->wear == v ? 0 : v; }
    return true;
}
int worn_acc(const Settings *s) { return s->wear > 0 && item_owned(s, s->wear - 1) ? s->wear - 1 : -1; }
int worn_bed(const Settings *s) { return s->bed > 0 && item_owned(s, IT_BED0 + s->bed - 1) ? s->bed - 1 : -1; }
