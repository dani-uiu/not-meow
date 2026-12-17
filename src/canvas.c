#include "canvas.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int strncasecmp_nm(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (x != y) return 1;
        if (!x) return 0;
    }
    return 0;
}
bool canvas_base(const char *typed, char *out, int cap) {
    while (*typed == ' ' || *typed == '\t') typed++;
    const char *host = typed;
    bool plain = false;
    if (!strncasecmp_nm(host, "https://", 8)) host += 8;
    else if (!strncasecmp_nm(host, "http://", 7)) { host += 7; plain = true; }
    int n = 0;
    while (host[n] && host[n] != '/' && host[n] != '?' && host[n] != '#' && host[n] != ' ') n++;
    if (n < 3 || !memchr(host, '.', (size_t)n)) {
        // let a local test server through: localhost or 127.0.0.1 with a port
        if (!(n >= 9 && (!strncmp(host, "localhost", 9) || !strncmp(host, "127.0.0.1", 9)))) return false;
    }
    for (int i = 0; i < n; i++) {
        char c = host[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == ':')) return false;
    }
    bool local = !strncmp(host, "localhost", 9) || !strncmp(host, "127.0.0.1", 9);
    snprintf(out, (size_t)cap, "%s%.*s", local && plain ? "http://" : "https://", n, host);
    for (char *c = out; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    return true;
}

static i64 number_after(const char *s, const char *key) {
    const char *p = strstr(s, key);
    if (!p) return 0;
    p += strlen(key);
    if (*p < '0' || *p > '9') return 0;
    return strtoll(p, 0, 10);
}
int canvas_parse_link(const char *link, i64 *course, i64 *item) {
    *course = number_after(link, "/courses/");
    *item = 0;
    if (!*course) return CL_NONE;
    if ((*item = number_after(link, "/assignments/"))) return CL_ASSIGNMENT;
    if ((*item = number_after(link, "/quizzes/"))) return CL_QUIZ;
    if ((*item = number_after(link, "/discussion_topics/"))) return CL_DISCUSSION;
    return CL_NONE;
}

void canvas_url_self(const char *base, char *out, int cap) { snprintf(out, (size_t)cap, "%s/api/v1/users/self", base); }
void canvas_url_submission(const char *base, i64 c, i64 a, char *out, int cap) {
    snprintf(out, (size_t)cap, "%s/api/v1/courses/%lld/assignments/%lld/submissions/self", base, (long long)c, (long long)a);
}
void canvas_url_lookup(const char *base, int kind, i64 c, i64 item, char *out, int cap) {
    snprintf(out, (size_t)cap, "%s/api/v1/courses/%lld/%s/%lld", base, (long long)c, kind == CL_QUIZ ? "quizzes" : "discussion_topics", (long long)item);
}
static void iso_day(i64 t, char *out) { When w = when_of(t); sprintf(out, "%04d-%02d-%02d", w.y, w.mo, w.d); }
void canvas_url_planner(const char *base, i64 now, char *out, int cap) {
    char a[16], b[16];
    iso_day(now - 86400, a); iso_day(now + 21 * 86400, b);
    snprintf(out, (size_t)cap, "%s/api/v1/planner/items?start_date=%s&end_date=%s&per_page=100", base, a, b);
}

static int by_status(int status, const char *body, JNode **json) {
    *json = 0;
    if (status == 0) return CV_NO_NET;
    if (status == 401) return CV_BAD_TOKEN;
    if (status == 404) return CV_NOT_FOUND;
    if (status >= 500) return CV_SERVER;
    JNode *j = json_parse(body);
    if (status == 403) {
        // Canvas answers 403 both for "not allowed" and for a token without rights
        json_free(j); return CV_BAD_TOKEN;
    }
    if (status < 200 || status >= 300) { json_free(j); return CV_ODD; }
    if (!j) return CV_NOT_CANVAS;
    if (j->type == J_OBJ && json_get(j, "errors")) { json_free(j); return CV_BAD_TOKEN; }
    *json = j;
    return -1;
}

static bool handed_in(const JNode *s) {
    JNode *ex = json_get(s, "excused");
    if (ex && ex->type == J_TRUE) return true;
    if (!json_is_null(s, "submitted_at")) return true;
    const char *ws = json_str(s, "workflow_state");
    return ws && (!strcmp(ws, "submitted") || !strcmp(ws, "graded") || !strcmp(ws, "pending_review") || !strcmp(ws, "complete"));
}
int canvas_read_submission(int status, const char *body) {
    JNode *j; int r = by_status(status, body, &j);
    if (r >= 0) return r;
    r = j->type != J_OBJ ? CV_ODD : handed_in(j) ? CV_DONE : CV_NOT_YET;
    json_free(j);
    return r;
}
int canvas_read_self(int status, const char *body, char *name, int cap) {
    JNode *j; int r = by_status(status, body, &j);
    if (r >= 0) return r;
    const char *n = json_str(j, "short_name");
    if (!n || !n[0]) n = json_str(j, "name");
    r = n ? CV_DONE : CV_ODD;
    if (n) str_copy(name, n, (size_t)cap);
    json_free(j);
    return r;
}
int canvas_read_lookup(int status, const char *body, i64 *assignment) {
    JNode *j; int r = by_status(status, body, &j);
    if (r >= 0) return r;
    *assignment = json_int(j, "assignment_id", 0);
    json_free(j);
    return CV_DONE;
}

int canvas_read_planner(Model *m, int status, const char *body, i64 now, int *changed) {
    *changed = 0;
    JNode *j; int r = by_status(status, body, &j);
    if (r >= 0) return r;
    if (j->type != J_ARR) { json_free(j); return CV_ODD; }
    for (JNode *it = j->child; it; it = it->next) {
        const char *type = json_str(it, "plannable_type");
        JNode *pl = json_get(it, "plannable");
        if (!type || !pl) continue;
        i64 course = json_int(it, "course_id", 0), assignment = 0;
        if (!strcmp(type, "assignment")) assignment = json_int(it, "plannable_id", 0);
        else if (!strcmp(type, "quiz") || !strcmp(type, "discussion_topic")) assignment = json_int(pl, "assignment_id", 0);
        if (!course || !assignment) continue;              // ungraded things, notes, announcements, events
        i64 due = iso8601(json_str(pl, "due_at"));
        if (!due) due = iso8601(json_str(it, "plannable_date"));
        if (!due) continue;
        bool done = false;
        JNode *sub = json_get(it, "submissions");
        if (sub && sub->type == J_OBJ) {
            JNode *a = json_get(sub, "submitted"), *b = json_get(sub, "excused"), *c = json_get(sub, "graded");
            done = (a && a->type == J_TRUE) || (b && b->type == J_TRUE) || (c && c->type == J_TRUE);
        }
        char src[96]; snprintf(src, sizeof src, "canvas:%lld:%lld", (long long)course, (long long)assignment);
        const char *title = json_str(pl, "title"); if (!title) title = "Canvas";
        const char *ctx = json_str(it, "context_name");
        char full[TITLE_MAX];
        if (ctx && ctx[0]) snprintf(full, sizeof full, "%s · %s", title, ctx); else str_copy(full, title, sizeof full);
        Task *t = task_by_source(m, src);
        if (!t) {
            if (done || due < now - 86400) continue;       // nothing to do about it
            if (!(t = task_add(m))) break;
            t->kind = KIND_DELIVER; t->free = FREE_CANVAS; t->created = now;
            t->canvas_course = course; t->canvas_assignment = assignment;
            str_copy(t->source, src, sizeof t->source);
            str_copy(t->title, full, sizeof t->title);
            t->due = due;
            ++*changed;
        } else if (t->state == ST_PENDING) {
            if (t->due != due || strcmp(t->title, full)) { t->due = due; str_copy(t->title, full, sizeof t->title); ++*changed; }
        }
        if (done && t->state == ST_PENDING) { task_finish(m, t, HOW_CANVAS, now); ++*changed; }
    }
    json_free(j);
    return CV_DONE;
}
