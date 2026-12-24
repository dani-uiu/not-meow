// Tasks that repeat on some days of the week. See repeat.h.
#include "repeat.h"
#include "history.h"
#include <string.h>

Repeat *repeat_find(const Model *m, int id) {
    if (!id) return 0;
    for (int i = 0; i < m->repeats; i++) if (m->repeat[i].id == id) return (Repeat *)&m->repeat[i];
    return 0;
}
static int free_id(const Model *m) {                 // stopping one clears its id from the tasks, so ids can come back
    int id = 1;
    while (repeat_find(m, id)) id++;
    return id;
}
Repeat *repeat_add(Model *m, const Repeat *like) {
    if (m->repeats >= REPEATS_MAX) return 0;
    int id = free_id(m);
    Repeat *r = &m->repeat[m->repeats++];
    *r = *like;
    r->id = id; r->last = 0;
    return r;
}
void repeat_remove(Model *m, int id) {
    for (int i = 0; i < m->n; i++) if (m->t[i].repeat == id) m->t[i].repeat = 0;
    for (int i = 0; i < m->repeats; i++) if (m->repeat[i].id == id) {
        memmove(&m->repeat[i], &m->repeat[i + 1], sizeof(Repeat) * (size_t)(m->repeats - i - 1));
        m->repeats--;
        return;
    }
}

// That time of today's clock. Where the clock skips over midnight it could land on yesterday.
static i64 today_at(i64 now, int mins) {
    When w = when_of(now);
    i64 t = time_of(w.y, w.mo, w.d, mins / 60, mins % 60, 0);
    return day_key(t) < day_key(now) ? t + 3600 : t;
}
static bool to_settle(const Repeat *r, i64 now) {
    if (!((r->days >> when_of(now).wday) & 1)) return false;
    return r->last < day_key(now) || r->last > day_key(now + 2 * 86400);   // that far ahead: the clock was wrong
}
static bool can_be_met(const Repeat *r, i64 now) {
    if (r->kind == KIND_DELIVER) return today_at(now, r->due) > now;
    When w = when_of(now);
    return now + (i64)r->minutes * 60 <= time_of(w.y, w.mo, w.d + 1, 0, 0, 0);
}
Task *repeat_make(Model *m, Repeat *r, i64 now) {
    if (!to_settle(r, now)) return 0;
    int today = day_key(now);
    bool have = false;
    for (int i = 0; i < m->n; i++) if (m->t[i].repeat == r->id && day_key(m->t[i].due) == today) have = true;
    if (have || !can_be_met(r, now)) { r->last = today; return 0; }
    Task *t = task_add(m);
    if (!t) return 0;
    for (int i = 0; i < m->n; i++) {                 // the one before gives way
        Task *o = &m->t[i];
        if (o->repeat != r->id || o->state != ST_PENDING || day_key(o->due) >= today || o->timer_started || o->witness_asked) continue;
        o->state = ST_GAVE_UP; o->how = HOW_NONE; o->done_at = now;
        Task was = *o; was.done_at = o->due; history_task(&m->s, &was);     // in the summary it goes on its own day
    }
    r->last = today;
    str_copy(t->title, r->title, sizeof t->title);
    str_copy(t->path, r->path, sizeof t->path);
    t->kind = r->kind; t->free = r->free; t->minutes = r->minutes;
    t->witness = r->witness; t->witness_wait = r->witness_wait;
    t->created = now;
    t->due = today_at(now, r->kind == KIND_TIME ? 12 * 60 : r->due);
    t->block = r->block;
    if (!r->block && r->plan >= 0) t->plan_at = today_at(now, r->plan);
    t->repeat = r->id; t->by_rule = true;
    return t;
}
bool repeats_due(const Model *m, i64 now) {
    if (m->n >= TASKS_MAX) return false;
    for (int i = 0; i < m->repeats; i++) if (to_settle(&m->repeat[i], now)) return true;
    return false;
}
bool repeat_tick(Model *m, i64 now) {
    if (!repeats_due(m, now)) return false;
    tick_rules(m, now);                              // yesterday closes before today begins
    bool any = false;
    for (int i = 0; i < m->repeats; i++) {
        int last = m->repeat[i].last;
        repeat_make(m, &m->repeat[i], now);
        any |= m->repeat[i].last != last;
    }
    return any;
}
i64 repeat_next(const Repeat *r, i64 now) {
    i64 noon = today_at(now, 12 * 60);
    if (to_settle(r, now) && can_be_met(r, now)) return noon;
    for (int i = 1; i <= 8; i++) {
        i64 d = noon + (i64)i * 86400;
        if (((r->days >> when_of(d).wday) & 1) && (day_key(d) > r->last || r->last > day_key(now + 2 * 86400))) return d;
    }
    return noon;
}

void repeats_repair(Model *m) {
    int n = m->repeats;
    m->repeats = 0;
    for (int i = 0; i < n; i++) {
        Repeat r = m->repeat[i];
        r.days &= 0x7F;
        if (r.kind != KIND_TIME) r.kind = KIND_DELIVER;
        if (r.kind == KIND_TIME) r.free = FREE_TIMER;
        bool path = r.free == FREE_FILE || r.free == FREE_COMMIT;
        if (!r.days || (r.kind == KIND_DELIVER && !(path && r.path[0]) && !(r.free == FREE_WITNESS && m->s.witnesses))) continue;
        if (r.minutes < 1 || r.minutes > 240) r.minutes = 25;
        if (r.due < 0 || r.due > 1439) r.due = 1439;
        if (r.witness < 0 || r.witness >= m->s.witnesses) r.witness = 0;
        if (r.witness_wait < 1 || r.witness_wait > 1440) r.witness_wait = 30;
        if (r.block && !block_find(&m->s, r.block)) r.block = 0;
        if (r.plan < 0 || r.plan > 1439 || r.block || (r.kind == KIND_DELIVER && r.plan >= r.due)) r.plan = -1;
        if (r.last < 0) r.last = 0;
        if (r.id < 1 || repeat_find(m, r.id)) r.id = free_id(m);
        m->repeat[m->repeats++] = r;
    }
    for (int i = 0; i < m->n; i++) if (m->t[i].repeat && !repeat_find(m, m->t[i].repeat)) m->t[i].repeat = 0;
}
