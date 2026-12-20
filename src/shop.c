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
    if (s->coins_day != today) { s->coins_day = today; s->coins_today = 0; }
    if (n > COINS_DAY_MAX - s->coins_today) n = COINS_DAY_MAX - s->coins_today;
    if (n <= 0) return 0;
    s->coins += n; s->coins_today += n;
    return n;
}
int coins_turns(Model *m, i64 now) {
    const Block *b = now >= m->s.pause_until ? block_working(m, now) : 0;
    if (b) { i64 u = 0; if (block_phase(b, now, &u) == PH_WORK) { m->s.turn_until = u; m->s.turn_work = b->work; } return 0; }
    if (m->s.turn_until && now >= m->s.turn_until) {
        focus_add(&m->s, m->s.turn_work, m->s.turn_until);
        m->s.turn_until = 0;
        return coins_add(&m->s, COINS_TURN, now);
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
void focus_add(Settings *s, int minutes, i64 now) {
    char wk[10]; iso_week(now, wk);
    if (strcmp(s->week, wk)) { str_copy(s->week, wk, sizeof s->week); s->week_minutes = 0; s->week_sent = 0; }
    if (minutes > 0) s->week_minutes += minutes;
}
int focus_this_week(const Settings *s, i64 now) { char wk[10]; iso_week(now, wk); return strcmp(s->week, wk) ? 0 : s->week_minutes; }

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
