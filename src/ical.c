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
static i64 to_unix(Stamp s) {
    if (s.utc) return s.day * 86400 + s.secs;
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
typedef struct {
    char uid[96], title[TITLE_MAX];
    Stamp start, end; bool has_end;
    int freq, interval, count; Stamp until; bool has_until;
    int byday;                       // bit per weekday, Sunday = bit 0
    i64 ex[32]; int nex;
    Stamp recid; bool is_override;
} Ev;

static void parse_rrule(Ev *e, char *v) {
    e->interval = 1;
    for (char *tok = strtok(v, ";"); tok; tok = strtok(0, ";")) {
        char *eq = strchr(tok, '='); if (!eq) continue;
        *eq = 0; char *k = tok, *x = eq + 1;
        if (!strcmp(k, "FREQ")) e->freq = !strcmp(x, "DAILY") ? F_DAILY : !strcmp(x, "WEEKLY") ? F_WEEKLY : !strcmp(x, "MONTHLY") ? F_MONTHLY : !strcmp(x, "YEARLY") ? F_YEARLY : F_NONE;
        else if (!strcmp(k, "INTERVAL")) { e->interval = atoi(x); if (e->interval < 1) e->interval = 1; }
        else if (!strcmp(k, "COUNT")) e->count = atoi(x);
        else if (!strcmp(k, "UNTIL")) { e->until = stamp(x); e->has_until = e->until.ok; }
        else if (!strcmp(k, "BYDAY")) {
            static const char *D[] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };
            for (char *d = x; *d; ) {
                char *c = strchr(d, ','); size_t l = c ? (size_t)(c - d) : strlen(d);
                if (l >= 2) for (int i = 0; i < 7; i++) if (!strncmp(d + l - 2, D[i], 2)) e->byday |= 1 << i;
                d += l; if (*d == ',') d++;
            }
        }
    }
}

typedef struct { CalEvent *out; int n, cap; i64 from, to; } Sink;
static void emit(Sink *s, const Ev *e, Stamp st) {
    i64 t = to_unix(st);
    if (t < s->from || t >= s->to) return;
    for (int i = 0; i < e->nex; i++) if (e->ex[i] == t) return;
    if (s->n >= s->cap) return;
    CalEvent *c = &s->out[s->n++];
    str_copy(c->uid, e->uid, sizeof c->uid);
    str_copy(c->title, e->title[0] ? e->title : "(sin título)", sizeof c->title);
    c->start = t; c->allday = st.dateonly;
    i64 len = 0;
    if (e->has_end) len = to_unix(e->end) - to_unix(e->start);
    else if (st.dateonly) len = 86400;
    c->end = t + (len > 0 ? len : 0);
}
static void expand(Sink *s, const Ev *e) {
    if (!e->start.ok) return;
    if (e->freq == F_NONE) { emit(s, e, e->start); return; }
    i64 until = e->has_until ? to_unix(e->until) : (i64)1 << 62;
    int made = 0;
    Stamp st = e->start;
    int y0, m0, d0; civil_from_days(e->start.day, &y0, &m0, &d0);
    for (int step = 0; step < 5000; step++) {
        Stamp cand[7]; int nc = 0;
        if (e->freq == F_DAILY) { cand[nc] = st; cand[nc].day = e->start.day + (i64)step * e->interval; nc++; }
        else if (e->freq == F_WEEKLY) {
            i64 week0 = e->start.day - weekday(e->start.day) + (i64)step * 7 * e->interval;
            int mask = e->byday ? e->byday : 1 << weekday(e->start.day);
            for (int wd = 0; wd < 7; wd++) if (mask >> wd & 1) {
                i64 dd = week0 + wd;
                if (dd < e->start.day) continue;
                cand[nc] = st; cand[nc].day = dd; nc++;
            }
        } else {
            int y = y0, m = m0;
            if (e->freq == F_MONTHLY) { int k = m0 - 1 + step * e->interval; y = y0 + k / 12; m = k % 12 + 1; }
            else y = y0 + step * e->interval;
            int yy, mm, dd; civil_from_days(days_from_civil(y, m, d0), &yy, &mm, &dd);
            if (mm == m) { cand[nc] = st; cand[nc].day = days_from_civil(y, m, d0); nc++; }   // skip the 31st in short months
        }
        for (int i = 0; i < nc; i++) {
            i64 t = to_unix(cand[i]);
            if (t > until || t >= s->to) return;
            if (e->count && made >= e->count) return;
            made++;
            emit(s, e, cand[i]);
        }
    }
}

static int by_start(const void *a, const void *b) {
    i64 x = ((const CalEvent *)a)->start, y = ((const CalEvent *)b)->start;
    return x < y ? -1 : x > y;
}
int ical_events(const char *text, i64 from, i64 to, CalEvent *out, int cap) {
    if (!text || !strstr(text, "BEGIN:VCALENDAR")) return -1;
    char *buf = unfold(text), *cur = buf;
    Sink s = { out, 0, cap, from, to };
    Ev *evs = 0; int nev = 0, evcap = 0;
    Ev e; bool in = false; int depth = 0;
    Prop p;
    while (next_prop(&cur, &p)) {
        if (!strcmp(p.name, "BEGIN")) {
            if (!strcmp(p.value, "VEVENT")) { memset(&e, 0, sizeof e); in = true; depth = 0; }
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
        else if (!strcmp(p.name, "DTSTART")) e.start = stamp(p.value);
        else if (!strcmp(p.name, "DTEND")) { e.end = stamp(p.value); e.has_end = e.end.ok; }
        else if (!strcmp(p.name, "RRULE")) parse_rrule(&e, p.value);
        else if (!strcmp(p.name, "RECURRENCE-ID")) { e.recid = stamp(p.value); e.is_override = e.recid.ok; }
        else if (!strcmp(p.name, "EXDATE")) {
            for (char *tok = strtok(p.value, ","); tok; tok = strtok(0, ","))
                if (e.nex < 32) { Stamp x = stamp(tok); if (x.ok) e.ex[e.nex++] = to_unix(x); }
        } else if (!strcmp(p.name, "STATUS") && !strcmp(p.value, "CANCELLED")) e.start.ok = false;
    }
    // a changed single instance replaces the one the repeat would have made
    for (int i = 0; i < nev; i++) if (evs[i].is_override)
        for (int k = 0; k < nev; k++) if (!evs[k].is_override && !strcmp(evs[k].uid, evs[i].uid) && evs[k].nex < 32)
            evs[k].ex[evs[k].nex++] = to_unix(evs[i].recid);
    for (int i = 0; i < nev; i++) expand(&s, &evs[i]);
    free(evs); free(buf);
    qsort(out, (size_t)s.n, sizeof *out, by_start);
    return s.n;
}
i64 ical_due(const CalEvent *e) {
    if (!e->allday) return e->start;
    When w = when_of(e->start);
    return time_of(w.y, w.mo, w.d, 23, 59, 0);
}
