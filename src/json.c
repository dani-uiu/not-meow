#include "json.h"
#include <stdlib.h>
#include <string.h>


// Everything lives in two blocks: the nodes and the strings. Nodes refer to
// each other by index while parsing, then become pointers at the end.
typedef struct { int type; int key, str; double num; int64_t inum; int child, next; } Raw;

typedef struct { const char *p; Raw *r; int nr, rcap; char *s; size_t sn, scap; int depth; bool bad; } Q;

static void ws(Q *q) { while (*q->p == ' ' || *q->p == '\n' || *q->p == '\r' || *q->p == '\t') q->p++; }
static int node(Q *q, int type) {
    if (q->nr == q->rcap) { q->rcap = q->rcap ? q->rcap * 2 : 64; q->r = realloc(q->r, sizeof(Raw) * (size_t)q->rcap); }
    Raw *r = &q->r[q->nr]; memset(r, 0, sizeof *r);
    r->type = type; r->key = r->str = r->child = r->next = -1;
    return q->nr++;
}
static void sput(Q *q, char c) {
    if (q->sn == q->scap) { q->scap = q->scap ? q->scap * 2 : 256; q->s = realloc(q->s, q->scap); }
    q->s[q->sn++] = c;
}
static void utf8(Q *q, unsigned c) {
    if (c < 0x80) sput(q, (char)c);
    else if (c < 0x800) { sput(q, (char)(0xC0 | c >> 6)); sput(q, (char)(0x80 | (c & 63))); }
    else if (c < 0x10000) { sput(q, (char)(0xE0 | c >> 12)); sput(q, (char)(0x80 | (c >> 6 & 63))); sput(q, (char)(0x80 | (c & 63))); }
    else { sput(q, (char)(0xF0 | c >> 18)); sput(q, (char)(0x80 | (c >> 12 & 63))); sput(q, (char)(0x80 | (c >> 6 & 63))); sput(q, (char)(0x80 | (c & 63))); }
}
static int hex4(const char *p) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i]; v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return -1;
    }
    return v;
}
static int string(Q *q) {          // returns offset into q->s
    if (*q->p != '"') { q->bad = true; return -1; }
    q->p++;
    int at = (int)q->sn;
    while (*q->p && *q->p != '"') {
        if (*q->p == '\\') {
            q->p++;
            char c = *q->p++;
            if (c == 'n') sput(q, '\n'); else if (c == 't') sput(q, '\t'); else if (c == 'r') sput(q, '\r');
            else if (c == 'b') sput(q, '\b'); else if (c == 'f') sput(q, '\f');
            else if (c == 'u') {
                int u = hex4(q->p); if (u < 0) { q->bad = true; return -1; }
                q->p += 4;
                if (u >= 0xD800 && u < 0xDC00 && q->p[0] == '\\' && q->p[1] == 'u') {
                    int lo = hex4(q->p + 2);
                    if (lo >= 0xDC00 && lo < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); q->p += 6; }
                }
                utf8(q, (unsigned)u);
            } else if (c) sput(q, c);
            else { q->bad = true; return -1; }
        } else sput(q, *q->p++);
    }
    if (*q->p != '"') { q->bad = true; return -1; }
    q->p++;
    sput(q, 0);
    return at;
}
static int value(Q *q) {
    ws(q);
    if (++q->depth > 64) { q->bad = true; return -1; }
    int n = -1;
    char c = *q->p;
    if (c == '{' || c == '[') {
        bool obj = c == '{';
        n = node(q, obj ? J_OBJ : J_ARR);
        q->p++; ws(q);
        int last = -1;
        if (*q->p == (obj ? '}' : ']')) q->p++;
        else for (;;) {
            int k = -1;
            if (obj) { ws(q); k = string(q); if (q->bad) break; ws(q); if (*q->p != ':') { q->bad = true; break; } q->p++; }
            int v = value(q);
            if (q->bad) break;
            q->r[v].key = k;
            if (last < 0) q->r[n].child = v; else q->r[last].next = v;
            last = v;
            ws(q);
            if (*q->p == ',') { q->p++; continue; }
            if (*q->p == (obj ? '}' : ']')) { q->p++; break; }
            q->bad = true; break;
        }
    } else if (c == '"') {
        n = node(q, J_STR); int s = string(q); q->r[n].str = s;
    } else if (!strncmp(q->p, "true", 4)) { n = node(q, J_TRUE); q->p += 4; }
    else if (!strncmp(q->p, "false", 5)) { n = node(q, J_FALSE); q->p += 5; }
    else if (!strncmp(q->p, "null", 4)) { n = node(q, J_NULL); q->p += 4; }
    else if (c == '-' || (c >= '0' && c <= '9')) {
        n = node(q, J_NUM);
        char *end;
        q->r[n].num = strtod(q->p, &end);
        q->r[n].inum = strtoll(q->p, 0, 10);
        if (end == q->p) q->bad = true;
        q->p = end;
    } else q->bad = true;
    q->depth--;
    return n;
}
JNode *json_parse(const char *text) {
    if (!text) return 0;
    Q q = { .p = text };
    if (text[0] == (char)0xEF && text[1] == (char)0xBB && text[2] == (char)0xBF) q.p += 3;
    // Canvas can prefix JSON with "while(1);" to stop hijacking.
    ws(&q);
    if (!strncmp(q.p, "while(1);", 9)) q.p += 9;
    value(&q);
    ws(&q);
    if (q.bad || *q.p || !q.nr) { free(q.r); free(q.s); return 0; }
    size_t nodes = sizeof(JNode) * (size_t)q.nr;
    char *blk = malloc(nodes + q.sn + 1);
    JNode *J = (JNode *)blk; char *S = blk + nodes;
    if (q.sn) memcpy(S, q.s, q.sn);
    for (int i = 0; i < q.nr; i++) {
        Raw *r = &q.r[i];
        J[i] = (JNode){ r->type, r->key >= 0 ? S + r->key : 0, r->str >= 0 ? S + r->str : 0, r->num, r->inum,
                        r->child >= 0 ? &J[r->child] : 0, r->next >= 0 ? &J[r->next] : 0 };
    }
    free(q.r); free(q.s);
    return J;
}
void json_free(JNode *root) { free(root); }
JNode *json_get(const JNode *o, const char *key) {
    if (!o || o->type != J_OBJ) return 0;
    for (JNode *c = o->child; c; c = c->next) if (c->key && !strcmp(c->key, key)) return c;
    return 0;
}
JNode *json_at(const JNode *a, int i) {
    if (!a || a->type != J_ARR) return 0;
    for (JNode *c = a->child; c; c = c->next) if (!i--) return c;
    return 0;
}
int json_len(const JNode *a) {
    int n = 0;
    if (a && (a->type == J_ARR || a->type == J_OBJ)) for (JNode *c = a->child; c; c = c->next) n++;
    return n;
}
const char *json_str(const JNode *o, const char *key) { JNode *v = json_get(o, key); return v && v->type == J_STR ? v->str : 0; }
int64_t json_int(const JNode *o, const char *key, int64_t fb) {
    JNode *v = json_get(o, key);
    if (!v) return fb;
    if (v->type == J_NUM) return v->inum;
    if (v->type == J_STR && v->str[0]) { char *e; long long x = strtoll(v->str, &e, 10); if (!*e) return x; }
    return fb;
}
bool json_is_null(const JNode *o, const char *key) { JNode *v = json_get(o, key); return !v || v->type == J_NULL; }

static int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static int num(const char *s, int n) { int v = 0; for (int i = 0; i < n; i++) { if (s[i] < '0' || s[i] > '9') return -1; v = v * 10 + s[i] - '0'; } return v; }
int64_t iso8601(const char *s) {
    if (!s || strlen(s) < 19) return 0;
    int y = num(s, 4), mo = num(s + 5, 2), d = num(s + 8, 2), h = num(s + 11, 2), mi = num(s + 14, 2), se = num(s + 17, 2);
    if (y < 0 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || mi < 0 || se < 0 || s[4] != '-' || (s[10] != 'T' && s[10] != ' ')) return 0;
    int64_t t = days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
    const char *z = s + 19;
    if (*z == '.') { z++; while (*z >= '0' && *z <= '9') z++; }
    if (*z == '+' || *z == '-') {
        int oh = num(z + 1, 2), om = z[3] == ':' ? num(z + 4, 2) : num(z + 3, 2);
        if (oh < 0 || om < 0) return 0;
        int64_t off = oh * 3600 + om * 60;
        t += *z == '+' ? -off : off;
    }
    return t;
}
