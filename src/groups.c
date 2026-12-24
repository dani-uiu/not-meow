#include "groups.h"
#include "json.h"
#include "sprites.h"
#include <stdio.h>
#include <string.h>

static const char *keys[] = { "misifus", "triki", "dami", "luna", "higgs", "molly", "felix", "pulga", "panpan", "biscuit" };
_Static_assert(sizeof keys / sizeof *keys == WHO_N, "one name per cat, as in the server (server/worker.js CATS)");
int who_from_key(const char *k) { for (int i = 0; i < WHO_N; i++) if (k && !strcmp(k, keys[i])) return i; return 0; }
const char *who_key(int who) { return who >= 0 && who < WHO_N ? keys[who] : keys[0]; }

static int esc(char *out, int cap, const char *s) {       // a JSON string, quotes included
    int n = 0;
    #define PUT(ch) do { if (n + 1 < cap) out[n] = (ch); n++; } while (0)
    PUT('"');
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
        if (*c == '"' || *c == '\\') { PUT('\\'); PUT((char)*c); }
        else if (*c < 0x20) PUT(' ');
        else PUT((char)*c);
    }
    PUT('"');
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return n;
    #undef PUT
}
int groups_profile(const Settings *s, int acc, char *out, int cap) {
    char name[80]; esc(name, sizeof name, s->my_name);
    return snprintf(out, (size_t)cap, "{\"name\":%s,\"cat\":\"%s\",\"acc\":%d,\"streak\":%d}", name, who_key(s->who), acc, s->streak);
}
bool groups_read_token(const char *body, char *token, int cap) {
    JNode *j = body ? json_parse(body) : 0;
    const char *t = j ? json_str(j, "token") : 0;
    bool ok = t && strlen(t) < (size_t)cap && strchr(t, '.');
    if (ok) str_copy(token, t, (size_t)cap);
    json_free(j);
    return ok;
}
bool groups_read_group(const char *body, char *code, char *name, int name_cap) {
    JNode *j = body ? json_parse(body) : 0;
    const char *c = j ? json_str(j, "code") : 0, *n = j ? json_str(j, "name") : 0;
    bool ok = c && strlen(c) == 6;
    if (ok) { str_copy(code, c, 8); str_copy(name, n ? n : "", (size_t)name_cap); }
    json_free(j);
    return ok;
}
bool groups_read_view(const char *body, GroupView *g) {
    memset(g, 0, sizeof *g);
    JNode *j = body ? json_parse(body) : 0;
    JNode *ms = j ? json_get(j, "members") : 0;
    if (!j || !ms || ms->type != J_ARR) { json_free(j); return false; }
    str_copy(g->code, json_str(j, "code") ? json_str(j, "code") : "", sizeof g->code);
    str_copy(g->name, json_str(j, "name") ? json_str(j, "name") : "", sizeof g->name);
    str_copy(g->week, json_str(j, "week") ? json_str(j, "week") : "", sizeof g->week);
    for (int i = 0; i < json_len(ms) && g->n < FRIENDS_MAX; i++) {
        JNode *m = json_at(ms, i); Friend *f = &g->f[g->n++];
        str_copy(f->name, json_str(m, "name") ? json_str(m, "name") : "?", sizeof f->name);
        f->who = who_from_key(json_str(m, "cat"));
        f->acc = (int)json_int(m, "acc", -1); f->streak = (int)json_int(m, "streak", 0);
        f->minutes = (int)json_int(m, "minutes", 0); f->goal = (int)json_int(m, "goal", 0); f->bet = (int)json_int(m, "bet", 0);
        JNode *me = json_get(m, "me"); f->me = me && me->type == J_TRUE;
    }
    json_free(j);
    return true;
}
bool groups_read_claim(const char *body, Claim *c) {
    memset(c, 0, sizeof *c);
    JNode *j = body ? json_parse(body) : 0;
    if (!j || !json_get(j, "payout")) { json_free(j); return false; }
    c->payout = (int)json_int(j, "payout", 0); c->bet = (int)json_int(j, "bet", 0);
    JNode *w = json_get(j, "won"), *h = json_get(j, "had_bet"), *a = json_get(j, "already");
    c->won = w && w->type == J_TRUE; c->had_bet = h && h->type == J_TRUE; c->already = a && a->type == J_TRUE;
    json_free(j);
    return true;
}
const char *groups_error(const char *body, char *out, int cap) {
    out[0] = 0;
    JNode *j = body ? json_parse(body) : 0;
    const char *e = j ? json_str(j, "error") : 0;
    if (e) str_copy(out, e, (size_t)cap);
    json_free(j);
    return out;
}
