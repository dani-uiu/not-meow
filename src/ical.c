#include "ical.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- dates without time zones ----------------------------------------------
static i64 days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    i64 era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    i64 doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static void civil_from_days(i64 z, int *y, int *m, int *d) {
    z += 719468;
    i64 era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    i64 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    i64 doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400 + (*m <= 2));
}
static int weekday(i64 days) { i64 w = (days + 4) % 7; return (int)(w < 0 ? w + 7 : w); }  // 0 = Sunday

// A moment as written in the file: the day, the time of day, and whether it was UTC.
typedef struct { i64 day; int secs; bool utc, dateonly, ok; } Stamp;
static int dig(const char *s, int n) { int v = 0; for (int i = 0; i < n; i++) { if (s[i] < '0' || s[i] > '9') return -1; v = v * 10 + s[i] - '0'; } return v; }
static Stamp stamp(const char *v) {
    Stamp s = { 0 };
    int y = dig(v, 4), mo = dig(v + 4, 2), d = dig(v + 6, 2);
    if (y < 0 || mo < 1 || mo > 12 || d < 1 || d > 31) return s;
    s.day = days_from_civil(y, mo, d); s.ok = true;
    if (v[8] != 'T') { s.dateonly = true; return s; }
    int h = dig(v + 9, 2), mi = dig(v + 11, 2), se = dig(v + 13, 2);
    if (h < 0 || mi < 0 || se < 0) { s.ok = false; return s; }
    s.secs = h * 3600 + mi * 60 + se;
    s.utc = v[15] == 'Z';
    return s;
}

// Splits a string in place, like strtok but with its own place to resume (strtok_r is not in MinGW).
static char *tok_next(char **rest, char sep) {
    char *t = *rest;
    if (!t || !*t) return 0;
    char *e = strchr(t, sep);
    if (e) { *e = 0; *rest = e + 1; } else *rest = t + strlen(t);
    return t;
}

// ---- time zones written in the file (VTIMEZONE) --------------------------------
// Google writes the zone of every event that repeats. When the file describes that
// zone, its rules are used; when it doesn't, the computer's own zone is.
enum { TZ_MAX = 16, TZ_PARTS = 8 };
typedef struct { int off; Stamp start; int month, nth, wday; bool yearly; Stamp until; bool has_until; } TzPart;
typedef struct { char id[80]; TzPart part[TZ_PARTS]; int nparts; } Zone;
typedef struct { Zone z[TZ_MAX]; int n; } Zones;

static int offset_of(const char *v) {           // "-0600" or "+053000"
    int sign = v[0] == '-' ? -1 : 1;
    if (v[0] != '-' && v[0] != '+') return 0;
    int h = dig(v + 1, 2), m = dig(v + 3, 2), se = v[5] ? dig(v + 5, 2) : 0;
    if (h < 0 || m < 0) return 0;
    return sign * (h * 3600 + m * 60 + (se > 0 ? se : 0));
}
// The day in month m of year y that is the nth (or, when nth < 0, the nth from the end) weekday wd.
static i64 nth_weekday(int y, int m, int nth, int wd) {
    if (nth > 0) {
        i64 first = days_from_civil(y, m, 1);
        i64 d = first + (wd - weekday(first) + 7) % 7 + (i64)(nth - 1) * 7;
        int yy, mm, dd; civil_from_days(d, &yy, &mm, &dd);
        return mm == m ? d : -1;
    }
    int ny = m == 12 ? y + 1 : y, nm = m == 12 ? 1 : m + 1;
    i64 last = days_from_civil(ny, nm, 1) - 1;
    i64 d = last - (weekday(last) - wd + 7) % 7 + (i64)(nth + 1) * 7;
    int yy, mm, dd; civil_from_days(d, &yy, &mm, &dd);
    return mm == m ? d : -1;
}
static const char *WD[] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };
static int wday_code(const char *s) { for (int i = 0; i < 7; i++) if (!strncmp(s, WD[i], 2)) return i; return -1; }

// Wall-clock seconds (as if the zone were UTC) when this part starts in year y, or -1.
static i64 part_onset(const TzPart *p, int y) {
    if (!p->start.ok) return -1;
    int y0, m0, d0; civil_from_days(p->start.day, &y0, &m0, &d0);
    if (!p->yearly) return y == y0 ? p->start.day * 86400 + p->start.secs : -1;
    if (y < y0) return -1;
    i64 day = p->nth ? nth_weekday(y, p->month ? p->month : m0, p->nth, p->wday) : days_from_civil(y, p->month ? p->month : m0, d0);
    if (day < 0) return -1;
    i64 t = day * 86400 + p->start.secs;
    if (p->has_until && t - p->off > p->until.day * 86400 + p->until.secs + (p->until.dateonly ? 86399 : 0)) return -1;
    return t;
}
static int zone_offset(const Zone *z, i64 wall) {
    int y, m, d; civil_from_days(wall >= 0 ? wall / 86400 : (wall - 86399) / 86400, &y, &m, &d);
    i64 best = -((i64)1 << 62); int off = z->nparts ? z->part[0].off : 0; bool found = false;
    for (int i = 0; i < z->nparts; i++)
        for (int yy = y - 1; yy <= y; yy++) {
            i64 t = part_onset(&z->part[i], yy);
            if (t >= 0 && t <= wall && t > best) { best = t; off = z->part[i].off; found = true; }
        }
    if (!found) {      // before every rule: the oldest part tells
        i64 first = (i64)1 << 62;
        for (int i = 0; i < z->nparts; i++) if (z->part[i].start.ok && z->part[i].start.day * 86400 < first) { first = z->part[i].start.day * 86400; off = z->part[i].off; }
    }
    return off;
}
static int zone_find(const Zones *zs, const char *params) {
    const char *p = params;
    while (p && *p) {
        if (!strncmp(p, "TZID=", 5)) {
            char id[80]; size_t n = 0; p += 5;
            if (*p == '"') p++;
            while (*p && *p != ';' && *p != '"' && n + 1 < sizeof id) id[n++] = *p++;
            id[n] = 0;
            for (int i = 0; i < zs->n; i++) if (!strcmp(zs->z[i].id, id)) return i;
            return -1;
        }
        p = strchr(p, ';'); if (p) p++;
    }
    return -1;
}
static i64 to_unix(const Zones *zs, int zone, Stamp s) {
    if (s.utc) return s.day * 86400 + s.secs;
    if (zone >= 0 && !s.dateonly) { i64 wall = s.day * 86400 + s.secs; return wall - zone_offset(&zs->z[zone], wall); }
    int y, m, d; civil_from_days(s.day, &y, &m, &d);
    return time_of(y, m, d, s.secs / 3600, s.secs / 60 % 60, s.secs % 60);
}

// ---- reading lines -----------------------------------------------------------
typedef struct { char name[48]; char params[160]; char *value; } Prop;

static char *unfold(const char *text) {
    size_t n = strlen(text);
    char *o = malloc(n + 1), *w = o;
    for (const char *p = text; *p; p++) {
        if (*p == '\r') continue;
        if (*p == '\n' && (p[1] == ' ' || p[1] == '\t')) { p++; continue; }
        *w++ = *p;
    }
    *w = 0;
    return o;
}
static bool next_prop(char **cur, Prop *pr) {
    char *line = *cur;
    if (!line || !*line) return false;
    char *e = strchr(line, '\n');
    if (e) { *e = 0; *cur = e + 1; } else *cur = line + strlen(line);
    char *colon = 0; bool q = false;
    for (char *c = line; *c; c++) { if (*c == '"') q = !q; else if (*c == ':' && !q) { colon = c; break; } }
    pr->name[0] = pr->params[0] = 0; pr->value = (char *)"";
    if (!colon) return true;
    *colon = 0; pr->value = colon + 1;
    char *semi = strchr(line, ';');
    if (semi) { *semi = 0; str_copy(pr->params, semi + 1, sizeof pr->params); }
    str_copy(pr->name, line, sizeof pr->name);
    for (char *c = pr->name; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    return true;
}
static void text_value(const char *v, char *out, size_t cap) {
    size_t n = 0;
    for (; *v && n + 1 < cap; v++) {
        if (*v == '\\' && v[1]) { v++; out[n++] = (*v == 'n' || *v == 'N') ? ' ' : *v; }
        else out[n++] = *v;
    }
    out[n] = 0;
    str_copy(out, out, cap);      // trims a cut character
}

// ---- events ------------------------------------------------------------------
enum { F_NONE, F_DAILY, F_WEEKLY, F_MONTHLY, F_YEARLY };
enum { EX_MAX = 64 };
typedef struct {
    char uid[96], title[TITLE_MAX];
    Stamp start, end; bool has_end; i64 dur; bool has_dur; int zone;
    int freq, interval, count; Stamp until; bool has_until;
    int byday;                       // bit per weekday, Sunday = bit 0
    int bynth[7][5], nnth[7];        // "2TU", "-1FR": which ones in the month (empty = every)
    int bymday[31], nmday;           // BYMONTHDAY, may be negative
    int bymonth;                     // bit per month, January = bit 1
    i64 ex[EX_MAX]; int nex;
    Stamp recid; bool is_override; int recid_zone;
    bool cancelled;
} Ev;

static void parse_rrule(Ev *e, char *v) {
    e->interval = 1;
    char *rest = v;
    for (char *tok; (tok = tok_next(&rest, ';')); ) {
        char *eq = strchr(tok, '='); if (!eq) continue;
        *eq = 0; char *k = tok, *x = eq + 1;
        if (!strcmp(k, "FREQ")) e->freq = !strcmp(x, "DAILY") ? F_DAILY : !strcmp(x, "WEEKLY") ? F_WEEKLY : !strcmp(x, "MONTHLY") ? F_MONTHLY : !strcmp(x, "YEARLY") ? F_YEARLY : F_NONE;
        else if (!strcmp(k, "INTERVAL")) { e->interval = atoi(x); if (e->interval < 1) e->interval = 1; }
        else if (!strcmp(k, "COUNT")) e->count = atoi(x);
        else if (!strcmp(k, "UNTIL")) { e->until = stamp(x); e->has_until = e->until.ok; }
        else if (!strcmp(k, "BYDAY")) {
            for (char *d = x; *d; ) {
                char *c = strchr(d, ','); size_t l = c ? (size_t)(c - d) : strlen(d);
                if (l >= 2) {
                    int wd = wday_code(d + l - 2);
                    if (wd >= 0) {
                        e->byday |= 1 << wd;
                        int n = l > 2 ? atoi(d) : 0;
                        if (n && e->nnth[wd] < 5) e->bynth[wd][e->nnth[wd]++] = n;
                    }
                }
                d += l; if (*d == ',') d++;
            }
        } else if (!strcmp(k, "BYMONTHDAY")) {
            for (char *d = x; *d && e->nmday < 31; ) { int n = atoi(d); if (n) e->bymday[e->nmday++] = n; d = strchr(d, ','); if (!d) break; d++; }
        } else if (!strcmp(k, "BYMONTH")) {
            for (char *d = x; *d; ) { int n = atoi(d); if (n >= 1 && n <= 12) e->bymonth |= 1 << n; d = strchr(d, ','); if (!d) break; d++; }
        }
    }
}

typedef struct { CalEvent *out; int n, cap; i64 from, to; const Zones *zs; } Sink;
static void emit(Sink *s, const Ev *e, Stamp st) {
    i64 t = to_unix(s->zs, e->zone, st);
    for (int i = 0; i < e->nex; i++) if (e->ex[i] == t) return;
    i64 len = 0;
    if (e->has_end) len = to_unix(s->zs, e->zone, e->end) - to_unix(s->zs, e->zone, e->start);
    else if (e->has_dur) len = e->dur;
    else if (st.dateonly) len = 86400;
    if (len < 0) len = 0;
    if (t < s->from || t >= s->to) return;
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 128;
        s->out = realloc(s->out, sizeof(CalEvent) * (size_t)s->cap);
    }
    CalEvent *c = &s->out[s->n++];
    str_copy(c->uid, e->uid, sizeof c->uid);
    str_copy(c->title, e->title[0] ? e->title : "(sin título)", sizeof c->title);
    c->start = t; c->allday = st.dateonly; c->end = t + len;
}
// The days of month m in year y that the rule picks, in order.
static int month_days(const Ev *e, int y, int m, int d0, i64 *out) {
    int n = 0;
    int ny = m == 12 ? y + 1 : y, nm = m == 12 ? 1 : m + 1;
    i64 first = days_from_civil(y, m, 1), last = days_from_civil(ny, nm, 1) - 1;
    int len = (int)(last - first + 1);
    if (e->byday && (e->freq == F_MONTHLY || e->freq == F_YEARLY)) {
        for (i64 d = first; d <= last; d++) {
            int wd = weekday(d);
            if (!(e->byday >> wd & 1)) continue;
            bool ok = !e->nnth[wd];
            int idx = (int)((d - first) / 7) + 1, from_end = -(int)((last - d) / 7) - 1;
            for (int i = 0; i < e->nnth[wd]; i++) if (e->bynth[wd][i] == idx || e->bynth[wd][i] == from_end) ok = true;
            if (ok && e->nmday) {      // both given: the day must fit both
                ok = false;
                for (int i = 0; i < e->nmday; i++) { int md = e->bymday[i] > 0 ? e->bymday[i] : len + 1 + e->bymday[i]; if (first + md - 1 == d) ok = true; }
            }
            if (ok) out[n++] = d;
        }
    } else if (e->nmday) {
        for (int k = 1; k <= len; k++)
            for (int i = 0; i < e->nmday; i++) { int md = e->bymday[i] > 0 ? e->bymday[i] : len + 1 + e->bymday[i]; if (md == k) { out[n++] = first + k - 1; break; } }
    } else if (d0 <= len) out[n++] = first + d0 - 1;      // the 31st is skipped in short months
    return n;
}
static void expand(Sink *s, const Ev *e) {
    if (!e->start.ok || e->cancelled) return;
    if (e->freq == F_NONE) { emit(s, e, e->start); return; }
    i64 until = (i64)1 << 62;
    if (e->has_until) {      // a plain date counts that whole day, in the event's own clock
        Stamp u = e->until;
        if (u.dateonly) { u.dateonly = false; u.secs = 86399; u.utc = e->start.utc; }
        until = to_unix(s->zs, e->zone, u);
    }
    int made = 0;
    Stamp st = e->start;
    int y0, m0, d0; civil_from_days(e->start.day, &y0, &m0, &d0);
    // a repeat with no count can start near the window instead of from its first day
    int step0 = 0;
    i64 from_day = s->from / 86400 - 2;
    if (!e->count && from_day > e->start.day) {
        if (e->freq == F_DAILY) step0 = (int)((from_day - e->start.day) / e->interval);
        else if (e->freq == F_WEEKLY) step0 = (int)((from_day - e->start.day) / (7 * e->interval));
        if (step0 > 0) step0--;
    }
    for (int step = step0; step < step0 + 5000; step++) {
        i64 days[64]; int nd = 0;
        if (e->freq == F_DAILY) days[nd++] = e->start.day + (i64)step * e->interval;
        else if (e->freq == F_WEEKLY) {
            i64 week0 = e->start.day - weekday(e->start.day) + (i64)step * 7 * e->interval;
            int mask = e->byday ? e->byday : 1 << weekday(e->start.day);
            for (int wd = 0; wd < 7; wd++) if (mask >> wd & 1) days[nd++] = week0 + wd;
        } else if (e->freq == F_MONTHLY) {
            int k = m0 - 1 + step * e->interval;
            nd = month_days(e, y0 + k / 12, k % 12 + 1, d0, days);
        } else {
            int y = y0 + step * e->interval;
            for (int m = 1; m <= 12 && nd < 32; m++) {
                if (e->bymonth ? !(e->bymonth >> m & 1) : m != m0) continue;
                nd += month_days(e, y, m, d0, days + nd);
            }
        }
        for (int i = 0; i < nd; i++) {
            if (days[i] < e->start.day) continue;
            Stamp c = st; c.day = days[i];
            i64 t = to_unix(s->zs, e->zone, c);
            if (t > until || t >= s->to) return;
            if (e->count && made >= e->count) return;
            made++;
            emit(s, e, c);
        }
    }
}

static i64 duration_of(const char *v) {     // "PT1H30M", "P1D", "-PT15M"
    i64 sign = 1, total = 0, n = 0; bool time = false;
    for (const char *p = v; *p; p++) {
        if (*p == '-') sign = -1;
        else if (*p == 'T') time = true;
        else if (*p >= '0' && *p <= '9') n = n * 10 + (*p - '0');
        else {
            if (*p == 'W') total += n * 7 * 86400;
            else if (*p == 'D') total += n * 86400;
            else if (*p == 'H' && time) total += n * 3600;
            else if (*p == 'M' && time) total += n * 60;
            else if (*p == 'S' && time) total += n;
            n = 0;
        }
    }
    return sign * total;
}

static void read_zones(char *cur, Zones *zs) {
    Prop p; int depth = 0; Zone *z = 0; TzPart *part = 0;
    while (next_prop(&cur, &p)) {
        if (!strcmp(p.name, "BEGIN")) {
            if (!strcmp(p.value, "VTIMEZONE") && zs->n < TZ_MAX) { z = &zs->z[zs->n++]; memset(z, 0, sizeof *z); depth = 1; }
            else if (z && depth == 1 && (!strcmp(p.value, "STANDARD") || !strcmp(p.value, "DAYLIGHT")) && z->nparts < TZ_PARTS) { part = &z->part[z->nparts++]; memset(part, 0, sizeof *part); depth = 2; }
            else if (z) depth++;
            continue;
        }
        if (!strcmp(p.name, "END")) {
            if (!z) continue;
            if (depth == 2) part = 0;
            if (--depth <= 0) { z = 0; depth = 0; }
            continue;
        }
        if (!z) continue;
        if (depth == 1 && !strcmp(p.name, "TZID")) str_copy(z->id, p.value, sizeof z->id);
        else if (depth == 2 && part) {
            if (!strcmp(p.name, "TZOFFSETTO")) part->off = offset_of(p.value);
            else if (!strcmp(p.name, "DTSTART")) part->start = stamp(p.value);
            else if (!strcmp(p.name, "RRULE")) {
                char *rest = p.value;
    for (char *tok; (tok = tok_next(&rest, ';')); ) {
                    if (!strcmp(tok, "FREQ=YEARLY")) part->yearly = true;
                    else if (!strncmp(tok, "BYMONTH=", 8)) part->month = atoi(tok + 8);
                    else if (!strncmp(tok, "UNTIL=", 6)) { part->until = stamp(tok + 6); part->has_until = part->until.ok; }
                    else if (!strncmp(tok, "BYDAY=", 6)) {
                        const char *d = tok + 6; size_t l = strlen(d);
                        if (l >= 2) { part->wday = wday_code(d + l - 2); part->nth = l > 2 ? atoi(d) : 1; if (part->wday < 0) part->nth = 0; }
                    }
                }
            }
        }
    }
}

static int by_start(const void *a, const void *b) {
    i64 x = ((const CalEvent *)a)->start, y = ((const CalEvent *)b)->start;
    return x < y ? -1 : x > y;
}
int ical_events(const char *text, i64 from, i64 to, CalEvent *out, int cap) {
    if (!text || !strstr(text, "BEGIN:VCALENDAR")) return -1;
    Zones *zs = calloc(1, sizeof *zs);
    char *zbuf = unfold(text); read_zones(zbuf, zs); free(zbuf);
    char *buf = unfold(text), *cur = buf;
    Sink s = { 0, 0, 0, from, to, zs };
    Ev *evs = 0; int nev = 0, evcap = 0;
    Ev e; bool in = false; int depth = 0;
    Prop p;
    while (next_prop(&cur, &p)) {
        if (!strcmp(p.name, "BEGIN")) {
            if (!strcmp(p.value, "VEVENT")) { memset(&e, 0, sizeof e); e.zone = e.recid_zone = -1; in = true; depth = 0; }
            else if (in) depth++;          // an alarm inside the event
            continue;
        }
        if (!strcmp(p.name, "END")) {
            if (in && depth) { depth--; continue; }
            if (in && !strcmp(p.value, "VEVENT")) {
                in = false;
                if (nev == evcap) { evcap = evcap ? evcap * 2 : 64; evs = realloc(evs, sizeof(Ev) * (size_t)evcap); }
                evs[nev++] = e;
            }
            continue;
        }
        if (!in || depth) continue;
        if (!strcmp(p.name, "UID")) str_copy(e.uid, p.value, sizeof e.uid);
        else if (!strcmp(p.name, "SUMMARY")) text_value(p.value, e.title, sizeof e.title);
        else if (!strcmp(p.name, "DTSTART")) { e.start = stamp(p.value); e.zone = zone_find(zs, p.params); }
        else if (!strcmp(p.name, "DTEND")) { e.end = stamp(p.value); e.has_end = e.end.ok; }
        else if (!strcmp(p.name, "DURATION")) { e.dur = duration_of(p.value); e.has_dur = true; }
        else if (!strcmp(p.name, "RRULE")) parse_rrule(&e, p.value);
        else if (!strcmp(p.name, "RECURRENCE-ID")) { e.recid = stamp(p.value); e.is_override = e.recid.ok; e.recid_zone = zone_find(zs, p.params); }
        else if (!strcmp(p.name, "EXDATE")) {
            int z = zone_find(zs, p.params);
            char *rest = p.value;
    for (char *tok; (tok = tok_next(&rest, ',')); )
                if (e.nex < EX_MAX) { Stamp x = stamp(tok); if (x.ok) e.ex[e.nex++] = to_unix(zs, z, x); }
        } else if (!strcmp(p.name, "STATUS") && !strcmp(p.value, "CANCELLED")) e.cancelled = true;
    }
    // a changed or cancelled single instance replaces the one the repeat would have made
    for (int i = 0; i < nev; i++) if (evs[i].is_override)
        for (int k = 0; k < nev; k++) if (!evs[k].is_override && !strcmp(evs[k].uid, evs[i].uid) && evs[k].nex < EX_MAX)
            evs[k].ex[evs[k].nex++] = to_unix(zs, evs[i].recid_zone, evs[i].recid);
    for (int i = 0; i < nev; i++) expand(&s, &evs[i]);
    free(evs); free(buf); free(zs);
    qsort(s.out, (size_t)s.n, sizeof *s.out, by_start);
    int n = s.n < cap ? s.n : cap;      // the soonest ones, whatever order the file had
    if (n) memcpy(out, s.out, sizeof *out * (size_t)n);
    free(s.out);
    return n;
}
i64 ical_due(const CalEvent *e) {
    if (!e->allday) return e->start;
    When w = when_of(e->start);
    return time_of(w.y, w.mo, w.d, 23, 59, 0);
}
