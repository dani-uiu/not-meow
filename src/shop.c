#include "shop.h"

static const Item items[IT_N] = {
    [ACC_MONO] = { "Moño", "Bow", 60, 0 },
    [ACC_FLOR] = { "Flor", "Flower", 40, 0 },
    [ACC_GORRITO] = { "Gorrito", "Beanie", 80, 0 },
    [ACC_LENTES] = { "Lentes", "Glasses", 100, 0 },
    [ACC_COLLAR] = { "Collar", "Collar", 70, 0 },
    [ACC_BUFANDA] = { "Bufanda", "Scarf", 90, 0 },
    [ACC_MEDALLA] = { "Medalla", "Medal", 0, 7 },
    [ACC_BIRRETE] = { "Birrete", "Graduation cap", 0, 30 },
    [ACC_CORONA] = { "Corona", "Crown", 0, 100 },
    [IT_BED0 + BED_CAJA] = { "Caja", "Box", 120, 0 },
    [IT_BED0 + BED_COJIN] = { "Cojín", "Cushion", 150, 0 },
    [IT_BED0 + BED_CANASTA] = { "Canasta", "Basket", 180, 0 },
};
const Item *shop_item(int it) { return it >= 0 && it < IT_N ? &items[it] : 0; }
bool item_is_bed(int it) { return it >= IT_BED0 && it < IT_N; }

int coins_for(const Task *t) {
    if (t->state != ST_DONE) return 0;
    if (t->kind == KIND_TIME) { int c = t->minutes / 5; return c < 1 ? 1 : c > 20 ? 20 : c; }
    switch (t->how) {
    case HOW_FILE: case HOW_CANVAS: case HOW_COMMIT: case HOW_WITNESS: return 10;
    case HOW_BY_HAND: return 3;
    default: return 0;            // the witness never answered: it freed itself, nobody saw it done
    }
}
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
    if (b) { i64 u = 0; if (block_phase(b, now, &u) == PH_WORK) m->s.turn_until = u; return 0; }
    if (m->s.turn_until && now >= m->s.turn_until) { m->s.turn_until = 0; return coins_add(&m->s, COINS_TURN, now); }
    return 0;
}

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
