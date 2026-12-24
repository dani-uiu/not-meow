// Knowing a little before when the cat will lie down. See notice.h.
#include "notice.h"
#include "bridge.h"

static bool covers(const Model *m, i64 at, bool sites) { return should_block(m, at) || (sites && should_block_sites(m, at)); }
// The same at a moment still to come. The app will apply its own rules by then: a timer
// that ran out or a focus block whose day ended no longer count. They only ever take
// pending tasks away, so they are worth trying only when the cat would cover.
static bool will_cover(const Model *m, i64 at, bool sites) {
    static Model then;
    if (!covers(m, at, sites)) return false;
    then = *m;
    tick_rules(&then, at);
    return covers(&then, at, sites);
}

i64 cover_start(const Model *m, i64 now, int margin, bool sites) {
    if (covers(m, now, sites)) return 0;
    i64 end = now + margin, best = 0;
    // hours, blocks, breaks and midnight all fall on whole minutes
    for (i64 t = now - now % 60 + 60; t <= end && !best; t += 60) if (will_cover(m, t, sites)) best = t;
    // these can fall between two of them
    #define TRY(when) do { i64 w_ = (when); if (w_ > now && w_ <= end && (!best || w_ < best) && will_cover(m, w_, sites)) best = w_; } while (0)
    TRY(m->s.pause_until);
    for (int i = 0; i < m->n; i++) {
        const Task *t = &m->t[i];
        if (t->state != ST_PENDING) continue;
        TRY(t->plan_at);
        TRY(t->due - (i64)m->s.net_hours * 3600);
    }
    #undef TRY
    return best;
}

bool cover_after_rest(const Model *m, i64 at) {
    for (int i = 0; i < m->s.blocks; i++) {
        i64 until = 0;
        if (block_phase(&m->s.block[i], at - 1, &until) != PH_REST || until != at) continue;
        for (int k = 0; k < m->n; k++) if (m->t[k].block == m->s.block[i].id && m->t[k].state == ST_PENDING) return true;
    }
    return false;
}

i64 notice_due(const Model *m, i64 now, bool sites) {
    if (!m->s.notice_min) return 0;
    i64 at = cover_start(m, now, m->s.notice_min * 60, sites);
    if (!at || at == m->s.notice_at) return 0;
    if (at - now > NOTICE_REST && cover_after_rest(m, at)) return 0;     // not yet
    return at;
}

int notice_minutes(i64 at, i64 now) { return (int)((at - now + 30) / 60); }
bool notice_choice_ok(int min) { return min == 0 || min == 5 || min == 10; }
