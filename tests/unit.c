// Checks for the parts that do not need a screen: rules, saving, the witness
// code, Canvas answers, calendars and git logs. Run with: make test
#include "../src/nm.h"
#include "../src/totp.h"
#include "../src/json.h"
#include "../src/canvas.h"
#include "../src/ical.h"
#include "../src/checks.h"
#include "../src/sprites.h"
#include "../src/bridge.h"
#include "../src/update.h"
#include "../src/shop.h"
#include "../src/notice.h"
#include "../src/history.h"
#include "../src/repeat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, runs;
#define CHECK(c) do { runs++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) { printf("missing %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1); size_t got = fread(b, 1, (size_t)n, f); b[got] = 0; fclose(f);
    return b;
}
static char dir[512];
static char *fixture(const char *name) { char p[700]; snprintf(p, sizeof p, "%s/%s", dir, name); return slurp(p); }

static void test_totp(void) {
    // RFC 6238 test vectors (SHA-1, key "12345678901234567890"), last 6 digits
    const uint8_t *k = (const uint8_t *)"12345678901234567890";
    CHECK(totp_at(k, 20, 59) == 287082);
    CHECK(totp_at(k, 20, 1111111109) == 81804);
    CHECK(totp_at(k, 20, 1111111111) == 50471);
    CHECK(totp_at(k, 20, 1234567890) == 5924);
    CHECK(totp_at(k, 20, 2000000000) == 279037);
    char b32[64]; base32_encode(k, 20, b32, sizeof b32);
    CHECK(!strcmp(b32, "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"));
    uint8_t back[40]; CHECK(base32_decode("gezd gnbv gy3t qojq gezd gnbv gy3t qojq", back, 40) == 20 && !memcmp(back, k, 20));
    CHECK(base32_decode("not base32!", back, 40) < 0);
    CHECK(totp_check(b32, "287 082", 59));
    CHECK(totp_check(b32, "287082", 59 + 30));      // one step late still works
    CHECK(!totp_check(b32, "287082", 59 + 90));
    CHECK(!totp_check(b32, "28708", 59));
    CHECK(!totp_check(b32, "28708a", 59));
    uint8_t h[20]; sha1((const uint8_t *)"abc", 3, h);
    CHECK(h[0] == 0xA9 && h[1] == 0x99 && h[19] == 0x9D);
    char link[300]; totp_link("Ana María", b32, link, sizeof link);
    CHECK(strstr(link, "otpauth://totp/Not%20Meow:Ana%20Mar%C3%ADa?secret=GEZD") == link);
}

static i64 at(int y, int mo, int d, int h, int mi) { return time_of(y, mo, d, h, mi, 0); }

static void test_rules(void) {
    Model m; model_defaults(&m);
    i64 now = at(2027, 1, 11, 10, 0);
    CHECK(!should_block(&m, now));                         // no apps chosen yet
    str_copy(m.s.app[0].id, "notepad.exe", sizeof m.s.app[0].id); m.s.apps = 1;
    CHECK(!should_block(&m, now));                         // nothing pending
    Task *t = task_add(&m);
    t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now; t->due = at(2027, 1, 15, 23, 59);
    CHECK(!task_counts(&m, t, now));                       // due Friday, it is Monday
    CHECK(!task_counts(&m, t, at(2027, 1, 15, 11, 58)));   // nobody planned it: only its last 12 hours count
    CHECK(task_counts(&m, t, at(2027, 1, 15, 11, 59)));
    CHECK(task_from(&m, t) == at(2027, 1, 15, 11, 59));
    t->plan_at = at(2027, 1, 13, 7, 0);                    // "I'll do it Wednesday at 7"
    CHECK(!task_counts(&m, t, at(2027, 1, 13, 6, 59)) && task_counts(&m, t, at(2027, 1, 13, 7, 0)));
    CHECK(task_from(&m, t) == at(2027, 1, 13, 7, 0));
    CHECK(!should_block(&m, at(2027, 1, 13, 7, 59)));      // before the day starts
    CHECK(should_block(&m, at(2027, 1, 13, 8, 0)));
    CHECK(!should_block(&m, at(2027, 1, 13, 21, 30)));     // after 9:30 PM
    m.s.net_hours = 36;
    t->plan_at = 0;
    CHECK(!task_counts(&m, t, at(2027, 1, 14, 11, 58)) && task_counts(&m, t, at(2027, 1, 14, 11, 59)));
    t->plan_at = at(2027, 1, 13, 7, 0); m.s.net_hours = 12;
    // a time task belongs to its day and is done by its timer
    Task *f = task_add(&m);
    f->kind = KIND_TIME; f->free = FREE_TIMER; f->minutes = 25; f->due = now; f->created = now;
    CHECK(task_counts(&m, f, now));
    f->timer_started = now;
    tick_rules(&m, now + 24 * 60);
    CHECK(f->state == ST_PENDING);
    tick_rules(&m, now + 25 * 60);
    CHECK(f->state == ST_DONE && f->how == HOW_TIMER && f->done_at == now + 25 * 60);
    // the witness wait runs out
    Task *w = task_add(&m);
    w->kind = KIND_DELIVER; w->free = FREE_WITNESS; w->due = now; w->witness_wait = 30; w->witness_asked = now;
    tick_rules(&m, now + 29 * 60); CHECK(w->state == ST_PENDING);
    tick_rules(&m, now + 30 * 60); CHECK(w->state == ST_DONE && w->how == HOW_WITNESS_LATE);
    // emergency exit
    CHECK(should_block(&m, at(2027, 1, 13, 9, 0)));
    m.s.streak = 4;
    emergency_exit(&m, at(2027, 1, 13, 9, 0));
    CHECK(m.s.streak == 0 && !should_block(&m, at(2027, 1, 13, 9, 30)) && should_block(&m, at(2027, 1, 13, 10, 1)));
    // hours across midnight
    Settings s = m.s; s.day_start = 22 * 60; s.day_end = 2 * 60;
    CHECK(in_hours(&s, at(2027, 1, 13, 23, 0)) && in_hours(&s, at(2027, 1, 14, 1, 0)) && !in_hours(&s, at(2027, 1, 14, 12, 0)));
    CHECK(parse_hhmm("9:30") == 570 && parse_hhmm("21:05") == 1265 && parse_hhmm("9 pm") == 1260 && parse_hhmm("12am") == 0);
    CHECK(parse_hhmm("25:00") < 0 && parse_hhmm("9:3") < 0 && parse_hhmm("") < 0 && parse_hhmm("24:00") == 1440);
}

static void test_blocks(void) {
    Model m; model_defaults(&m);
    str_copy(m.s.app[0].id, "notepad.exe", sizeof m.s.app[0].id); m.s.apps = 1;
    // Tuesdays and Thursdays, 4 to 7 PM, 50 minutes of work and 10 of rest
    Block *b = block_add(&m.s);
    CHECK(b && b->id == 1);
    str_copy(b->name, "Tarde de estudio", sizeof b->name);
    b->days = (1 << 2) | (1 << 4); b->start = 16 * 60; b->end = 19 * 60; b->work = 50; b->rest = 10;
    i64 until = 0;
    CHECK(block_phase(b, at(2027, 1, 12, 15, 59), 0) == PH_OUT);          // Tuesday, before
    CHECK(block_phase(b, at(2027, 1, 12, 16, 0), &until) == PH_WORK && until == at(2027, 1, 12, 16, 50));
    CHECK(block_phase(b, at(2027, 1, 12, 16, 50), &until) == PH_REST && until == at(2027, 1, 12, 17, 0));
    CHECK(block_phase(b, at(2027, 1, 12, 17, 0), 0) == PH_WORK);
    CHECK(block_phase(b, at(2027, 1, 12, 18, 55), &until) == PH_REST && until == at(2027, 1, 12, 19, 0));
    CHECK(block_phase(b, at(2027, 1, 12, 19, 0), 0) == PH_OUT);
    CHECK(block_phase(b, at(2027, 1, 13, 16, 30), 0) == PH_OUT);          // Wednesday is not one of its days
    CHECK(block_ahead(b, at(2027, 1, 12, 20, 0), at(2027, 1, 14, 16, 1)) && !block_ahead(b, at(2027, 1, 12, 20, 0), at(2027, 1, 14, 16, 0)));
    // two tasks in it
    Task *a = task_add(&m), *c = task_add(&m);
    a->kind = KIND_DELIVER; a->free = FREE_FILE; a->due = at(2027, 1, 15, 23, 59); a->block = 1;
    c->kind = KIND_DELIVER; c->free = FREE_FILE; c->due = at(2027, 1, 15, 23, 59); c->block = 1;
    CHECK(task_from(&m, a) == 0);
    CHECK(!task_counts(&m, a, at(2027, 1, 12, 15, 0)) && task_counts(&m, a, at(2027, 1, 12, 16, 10)));
    CHECK(should_block(&m, at(2027, 1, 12, 16, 10)) && !should_block(&m, at(2027, 1, 12, 16, 55)));   // the break is free
    CHECK(block_working(&m, at(2027, 1, 12, 16, 10)) == b && block_resting(&m, at(2027, 1, 12, 16, 55), &until) == b);
    CHECK(!task_counts(&m, a, at(2027, 1, 15, 11, 58)));                    // Friday: no block left, nothing until the net
    CHECK(task_counts(&m, a, at(2027, 1, 15, 11, 59)));
    // a block outside your hours still counts: you chose it
    b->start = 22 * 60; b->end = 23 * 60;
    CHECK(should_block(&m, at(2027, 1, 12, 22, 10)));
    b->start = 16 * 60; b->end = 19 * 60;
    // once its tasks are done, the block leaves you alone
    a->state = c->state = ST_DONE;
    CHECK(!block_working(&m, at(2027, 1, 12, 16, 10)) && !should_block(&m, at(2027, 1, 12, 16, 10)));
    a->state = ST_PENDING;
    // no breaks
    b->rest = 0;
    CHECK(block_phase(b, at(2027, 1, 12, 18, 59), &until) == PH_WORK && until == at(2027, 1, 12, 19, 0));
    b->rest = 10;
    // only once
    Block *once = block_add(&m.s);
    once->date = 20270113; once->days = 0; once->start = 9 * 60; once->end = 10 * 60; once->work = 25; once->rest = 5;
    CHECK(block_phase(once, at(2027, 1, 13, 9, 26), 0) == PH_REST && block_phase(once, at(2027, 1, 20, 9, 10), 0) == PH_OUT);
    // a time task in a block that already ended today falls back to its day
    Task *f = task_add(&m);
    f->kind = KIND_TIME; f->free = FREE_TIMER; f->minutes = 25; f->due = at(2027, 1, 13, 12, 0); f->block = once->id;
    CHECK(!task_counts(&m, f, at(2027, 1, 13, 8, 0)) && task_counts(&m, f, at(2027, 1, 13, 9, 5)) && task_counts(&m, f, at(2027, 1, 13, 10, 30)));
    // saving keeps everything; removing a block frees its tasks
    a->plan_at = 0; c->plan_at = at(2027, 1, 14, 17, 30); c->block = 0; c->state = ST_PENDING;
    char *txt = model_write(&m);
    Model r; model_read(&r, txt); free(txt);
    CHECK(r.s.blocks == 2 && r.s.block[0].id == 1 && !strcmp(r.s.block[0].name, "Tarde de estudio") && r.s.block[0].days == ((1 << 2) | (1 << 4)));
    CHECK(r.s.block[1].date == 20270113 && r.s.block[1].work == 25 && r.s.block[1].rest == 5 && r.s.next_block == 3);
    CHECK(r.t[0].block == 1 && r.t[1].plan_at == at(2027, 1, 14, 17, 30) && r.s.net_hours == 12);
    block_remove(&r, 1);
    CHECK(r.s.blocks == 1 && r.t[0].block == 0 && block_find(&r.s, 1) == 0);
    // a hand edit that points at a block that is gone
    Model h; model_read(&h, "[settings]\nnet_hours=999\n[task]\nid=4\nkind=1\nblock=9\n");
    CHECK(h.s.net_hours == 12 && h.t[0].block == 0);
}

static void test_streak(void) {
    Model m; model_defaults(&m);
    i64 d0 = at(2027, 1, 4, 12, 0);
    day_roll(&m, d0);
    for (int i = 0; i < 7; i++) {
        i64 day = d0 + (i64)i * 86400;
        Task *t = task_add(&m); t->kind = KIND_TIME; t->minutes = 25; t->due = day;
        task_finish(&m, t, HOW_TIMER, day);
        day_roll(&m, day + 86400);
        CHECK(m.s.streak == i + 1);
    }
    CHECK(!m.s.luna && m.s.best_streak == 7);   // a streak no longer unlocks Luna: only the Konami code does
    // a forgotten focus block breaks it
    i64 day = d0 + 7 * 86400;
    Task *t = task_add(&m); t->kind = KIND_TIME; t->minutes = 25; t->due = day;
    day_roll(&m, day + 86400);
    CHECK(m.s.streak == 0 && t->state == ST_GAVE_UP && m.s.best_streak == 7);
    // a day with nothing to do keeps it as it was
    m.s.streak = 3;
    day_roll(&m, day + 2 * 86400);
    CHECK(m.s.streak == 3);
    // finished tasks are forgotten after a while, imported ones only once they are past
    int before = m.n;
    day_roll(&m, day + 10 * 86400);
    CHECK(m.n < before);
}

static void test_save(void) {
    Model m; model_defaults(&m);
    str_copy(m.s.canvas_url, "https://experiencia21.tec.mx", sizeof m.s.canvas_url);
    str_copy(m.s.canvas_token, "7~abc\\def", sizeof m.s.canvas_token);
    m.s.apps = 2; str_copy(m.s.app[0].id, "Discord.exe", 160); str_copy(m.s.app[0].name, "Discord", 80);
    str_copy(m.s.app[1].id, "com.valvesoftware.steam", 160);
    m.s.witnesses = 1; str_copy(m.s.witness[0].name, "Mamá", 48); str_copy(m.s.witness[0].secret, "JBSWY3DPEHPK3PXP", 40);
    m.s.streak = 5; m.s.luna = true; m.s.who = WHO_LUNA;
    Task *t = task_add(&m);
    str_copy(t->title, "Ensayo\nde [historia] = 3", sizeof t->title);
    t->kind = KIND_DELIVER; t->free = FREE_CANVAS; t->due = 1800000000; t->canvas_course = 12; t->canvas_assignment = 345;
    str_copy(t->source, "canvas:12:345", sizeof t->source);
    char *txt = model_write(&m);
    Model r; model_read(&r, txt);
    CHECK(!strcmp(r.s.canvas_token, "7~abc\\def"));
    CHECK(r.s.apps == 2 && !strcmp(r.s.app[0].name, "Discord") && !strcmp(r.s.app[1].id, "com.valvesoftware.steam"));
    CHECK(r.s.witnesses == 1 && !strcmp(r.s.witness[0].name, "Mamá"));
    CHECK(r.n == 1 && !strcmp(r.t[0].title, "Ensayo\nde [historia] = 3") && r.t[0].canvas_assignment == 345 && r.t[0].due == 1800000000);
    CHECK(r.s.who == WHO_LUNA && r.s.streak == 5 && r.next_id == m.next_id);
    CHECK(r.s.canvas_import && r.s.autostart);
    free(txt);
    // a broken hand edit does not break the app
    model_read(&r, "[settings]\nwho=99\nday_start=-5\n[task]\nid=7\nkind=4\nfree=12\nwitness=3\n[nonsense]\nx=1\n");
    CHECK(r.s.who == WHO_MISIFUS && r.s.day_start == 480 && r.n == 1 && r.t[0].kind == KIND_DELIVER && r.t[0].free == FREE_TIMER && r.next_id == 8);
    model_read(&r, "[settings]\nwho=8\n");          // Pan-Pan keeps its number
    CHECK(r.s.who == WHO_PANPAN);
    model_read(&r, "[settings]\nwho=9\n");          // Biscuit, the last cat, keeps its number
    CHECK(r.s.who == WHO_BISCUIT);
    model_read(&r, "[settings]\nwho=3\n");          // Luna, but not unlocked
    CHECK(r.s.who == WHO_MISIFUS);
    model_read(&r, "");
    CHECK(r.n == 0 && r.s.day_end == 1290);
}

static void test_json(void) {
    JNode *j = json_parse("{\"a\":[1,2,{\"b\":\"x\\u00e9\\ud83d\\ude00\"}],\"n\":null,\"t\":true,\"big\":123456789012}");
    CHECK(j && json_len(json_get(j, "a")) == 3);
    CHECK(!strcmp(json_str(json_at(json_get(j, "a"), 2), "b"), "x\xc3\xa9\xf0\x9f\x98\x80"));
    CHECK(json_is_null(j, "n") && json_is_null(j, "missing") && !json_is_null(j, "t"));
    CHECK(json_int(j, "big", 0) == 123456789012LL);
    json_free(j);
    CHECK(!json_parse("<html>"));
    CHECK(!json_parse("{\"a\":1,}"));
    CHECK(!json_parse("{\"a\":1} trailing"));
    CHECK(!json_parse(""));
    j = json_parse("while(1);[1]"); CHECK(j && json_len(j) == 1); json_free(j);
    CHECK(iso8601("2026-12-18T05:59:59Z") == 1797573599);
    CHECK(iso8601("2026-12-17T23:59:59-06:00") == 1797573599);
    CHECK(iso8601("2026-12-18T05:59:59.123Z") == 1797573599);
    CHECK(iso8601("nope") == 0 && iso8601(0) == 0);
}

static void test_canvas(void) {
    char b[300];
    CHECK(canvas_base("experiencia21.tec.mx/courses/1", b, sizeof b) && !strcmp(b, "https://experiencia21.tec.mx"));
    CHECK(canvas_base(" HTTPS://School.Instructure.com/ ", b, sizeof b) && !strcmp(b, "https://school.instructure.com"));
    CHECK(canvas_base("http://127.0.0.1:8765", b, sizeof b) && !strcmp(b, "http://127.0.0.1:8765"));
    CHECK(canvas_base("http://school.edu", b, sizeof b) && !strcmp(b, "https://school.edu"));   // never send a token over plain http
    CHECK(!canvas_base("hola", b, sizeof b));
    CHECK(!canvas_base("", b, sizeof b));
    CHECK(!canvas_base("a b.com", b, sizeof b));
    CHECK(!canvas_base("evil.com@x", b, sizeof b));
    i64 c, a;
    CHECK(canvas_parse_link("https://experiencia21.tec.mx/courses/53/assignments/1290?module_item_id=9", &c, &a) == CL_ASSIGNMENT && c == 53 && a == 1290);
    CHECK(canvas_parse_link("https://x.instructure.com/courses/1/quizzes/77", &c, &a) == CL_QUIZ && a == 77);
    CHECK(canvas_parse_link("https://x.instructure.com/courses/1/discussion_topics/8", &c, &a) == CL_DISCUSSION && a == 8);
    CHECK(canvas_parse_link("https://x.instructure.com/courses/1/pages/intro", &c, &a) == CL_NONE);
    CHECK(canvas_parse_link("cualquier cosa", &c, &a) == CL_NONE);
    canvas_url_submission("https://s.edu", 1, 2, b, sizeof b);
    CHECK(!strcmp(b, "https://s.edu/api/v1/courses/1/assignments/2/submissions/self"));

    struct { const char *file; int status, want; } cases[] = {
        { "sub_submitted.json", 200, CV_DONE }, { "sub_unsubmitted.json", 200, CV_NOT_YET },
        { "sub_graded_no_file.json", 200, CV_DONE }, { "sub_late.json", 200, CV_DONE },
        { "sub_pending_review.json", 200, CV_DONE }, { "sub_excused.json", 200, CV_DONE },
        { "sub_missing.json", 200, CV_NOT_YET }, { "err_401.json", 401, CV_BAD_TOKEN },
        { "err_401.json", 200, CV_BAD_TOKEN }, { "err_404.json", 404, CV_NOT_FOUND },
        { "login_page.html", 200, CV_NOT_CANVAS }, { "sub_unsubmitted.json", 503, CV_SERVER },
        { "sub_unsubmitted.json", 0, CV_NO_NET }, { "err_401.json", 403, CV_BAD_TOKEN },
        { "sub_unsubmitted.json", 302, CV_ODD },
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        char *body = fixture(cases[i].file);
        int got = canvas_read_submission(cases[i].status, body);
        if (got != cases[i].want) printf("  %s %d -> %d, wanted %d\n", cases[i].file, cases[i].status, got, cases[i].want);
        CHECK(got == cases[i].want);
        free(body);
    }
    char name[64] = "";
    char *self = fixture("self.json");
    CHECK(canvas_read_self(200, self, name, sizeof name) == CV_DONE && !strcmp(name, "Daniel"));
    free(self);
    i64 asg = 0; char *quiz = fixture("quiz.json");
    CHECK(canvas_read_lookup(200, quiz, &asg) == CV_DONE && asg == 9911);
    free(quiz);

    Model m; model_defaults(&m);
    i64 now = 1797573599 - 3 * 86400;        // Dec 14 2026
    char *pl = fixture("planner.json"); int changed;
    CHECK(canvas_read_planner(&m, 200, pl, now, &changed) == CV_DONE);
    // 6 items: 2 assignments to do, 1 quiz to do, 1 already submitted, 1 ungraded discussion, 1 calendar event
    CHECK(m.n == 3 && changed == 3);
    Task *t = task_by_source(&m, "canvas:501:7001");
    CHECK(t && t->free == FREE_CANVAS && t->kind == KIND_DELIVER && t->canvas_course == 501 && t->due == iso8601("2026-12-18T05:59:00Z"));
    CHECK(t && strstr(t->title, "Ensayo final") && strstr(t->title, "Historia"));
    CHECK(task_by_source(&m, "canvas:502:9911"));       // the quiz, by its assignment
    CHECK(!task_by_source(&m, "canvas:501:7004"));      // already handed in: not added
    // the same answer again changes nothing; then one of them gets handed in
    CHECK(canvas_read_planner(&m, 200, pl, now, &changed) == CV_DONE && changed == 0 && m.n == 3);
    free(pl);
    pl = fixture("planner_after.json");
    CHECK(canvas_read_planner(&m, 200, pl, now + 3600, &changed) == CV_DONE);
    t = task_by_source(&m, "canvas:501:7001");
    CHECK(t && t->state == ST_DONE && t->how == HOW_CANVAS);
    t = task_by_source(&m, "canvas:501:7002");
    CHECK(t && t->state == ST_PENDING && t->due == iso8601("2026-12-20T05:59:00Z"));   // the due date moved
    free(pl);
    CHECK(canvas_read_planner(&m, 401, "{\"errors\":[{\"message\":\"Invalid access token.\"}]}", now, &changed) == CV_BAD_TOKEN);
    CHECK(canvas_read_planner(&m, 200, "{\"not\":\"a list\"}", now, &changed) == CV_ODD);
}


// What Google, Outlook and Canvas write that the first file doesn't have.
static int find_title(CalEvent *ev, int n, const char *t, int k) { for (int i = 0; i < n; i++) if (!strcmp(ev[i].title, t) && !k--) return i; return -1; }
static void test_ical_more(void) {
    static const char ics[] =
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
        "BEGIN:VEVENT\r\nUID:nueva-york\r\nSUMMARY:Junta en Nueva York\r\n"
        "DTSTART;TZID=\"America/New_York\":20270301T100000\r\nDTEND;TZID=\"America/New_York\":20270301T110000\r\n"
        "RRULE:FREQ=WEEKLY;BYDAY=MO;UNTIL=20271130\r\nEND:VEVENT\r\n"
        "BEGIN:VTIMEZONE\r\nTZID:America/New_York\r\n"
        "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:-0500\r\nTZOFFSETTO:-0400\r\nDTSTART:19700308T020000\r\nRRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU\r\nEND:DAYLIGHT\r\n"
        "BEGIN:STANDARD\r\nTZOFFSETFROM:-0400\r\nTZOFFSETTO:-0500\r\nDTSTART:19701101T020000\r\nRRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU\r\nEND:STANDARD\r\n"
        "END:VTIMEZONE\r\n"
        "BEGIN:VEVENT\r\nUID:martes\r\nSUMMARY:Segundo martes\r\nDTSTART:20270112T180000Z\r\nRRULE:FREQ=MONTHLY;BYDAY=2TU\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:viernes\r\nSUMMARY:Ultimo viernes\r\nDTSTART:20270129T180000Z\r\nRRULE:FREQ=MONTHLY;BYDAY=-1FR;COUNT=3\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:dia15\r\nSUMMARY:Renta\r\nDTSTART;VALUE=DATE:20270101\r\nRRULE:FREQ=MONTHLY;BYMONTHDAY=15,-1\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:hasta\r\nSUMMARY:Hasta el viernes\r\nDTSTART:20270301T170000Z\r\nRRULE:FREQ=DAILY;UNTIL=20270305\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:cancelada\r\nSTATUS:CANCELLED\r\nSUMMARY:Cancelada antes de su hora\r\nDTSTART:20270302T170000Z\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:serie\r\nSUMMARY:Serie\r\nDTSTART:20270301T200000Z\r\nDURATION:PT45M\r\nRRULE:FREQ=DAILY;COUNT=3\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:serie\r\nSUMMARY:Serie\r\nRECURRENCE-ID:20270302T200000Z\r\nDTSTART:20270302T200000Z\r\nSTATUS:CANCELLED\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:vieja\r\nSUMMARY:Desde 2010\r\nDTSTART:20100101T120000Z\r\nRRULE:FREQ=DAILY\r\nEND:VEVENT\r\n"
        "END:VCALENDAR\r\n";
    static CalEvent ev[1000];
    int n = ical_events(ics, 1803859200 /* 2027-03-01 00:00 UTC */, 1803859200 + 400 * 86400, ev, 1000);
    CHECK(n > 0);
    // New York: 10 AM there is 15:00 UTC in winter and 14:00 UTC once their clocks move (Mar 14, Nov 7)
    int a = find_title(ev, n, "Junta en Nueva York", 1), b = find_title(ev, n, "Junta en Nueva York", 2);
    CHECK(a >= 0 && ev[a].start == 1804518000 && b >= 0 && ev[b].start == 1805119200);
    CHECK(ev[b].end - ev[b].start == 3600);
    int nov = 0; for (int i = 0; i < n; i++) if (!strcmp(ev[i].title, "Junta en Nueva York")) { if (ev[i].start == 1825077600) nov |= 1; if (ev[i].start == 1825686000) nov |= 2; }
    CHECK(nov == 3);
    int last = -1; for (int i = 0; i < n; i++) if (!strcmp(ev[i].title, "Junta en Nueva York")) last = i;
    CHECK(last >= 0 && ev[last].start == 1827500400);   // Nov 29, the last Monday before UNTIL
    // second Tuesday: Mar 9 2027, Apr 13 2027
    a = find_title(ev, n, "Segundo martes", 0); b = find_title(ev, n, "Segundo martes", 1);
    CHECK(a >= 0 && ev[a].start == 1804615200 && b >= 0 && ev[b].start == 1807639200);
    // last Friday, three times from January: only Mar 26 is in the window
    CHECK(find_title(ev, n, "Ultimo viernes", 0) >= 0 && find_title(ev, n, "Ultimo viernes", 1) < 0);
    // the 15th and the last day of each month, all day
    a = find_title(ev, n, "Renta", 0); b = find_title(ev, n, "Renta", 1);
    CHECK(a >= 0 && ev[a].allday && when_of(ev[a].start).d == 15 && when_of(ev[b].start).d == 31);
    // UNTIL as a plain date counts that whole day
    int hasta = 0; for (int i = 0; i < n; i++) hasta += !strcmp(ev[i].title, "Hasta el viernes");
    CHECK(hasta == 5);
    CHECK(find_title(ev, n, "Cancelada antes de su hora", 0) < 0);
    // a series with one day cancelled, and DURATION in place of DTEND
    int serie = 0; for (int i = 0; i < n; i++) if (!strcmp(ev[i].title, "Serie")) { serie++; CHECK(ev[i].end - ev[i].start == 45 * 60); }
    CHECK(serie == 2);
    // a daily thing from 2010 still shows in 2027 and later
    a = find_title(ev, n, "Desde 2010", 0);
    CHECK(a >= 0 && ev[a].start == 1803902400);
    // more events than room: the soonest ones are kept
    CalEvent few[3];
    CHECK(ical_events(ics, 1803859200, 1803859200 + 400 * 86400, few, 3) == 3);
    CHECK(few[0].start <= few[1].start && few[1].start <= few[2].start && few[0].start == ev[0].start);
}

static void test_ical(void) {
    char *ics = fixture("calendar.ics");
    CalEvent ev[64];
    i64 from = at(2027, 1, 4, 0, 0), to = at(2027, 1, 18, 0, 0);
    int n = ical_events(ics, from, to, ev, 64);
    for (int i = 0; i < n; i++) { When w = when_of(ev[i].start); printf("  %04d-%02d-%02d %02d:%02d %s\n", w.y, w.mo, w.d, w.h, w.mi, ev[i].title); }
    // a Mon/Wed class for two weeks, minus a skipped Monday and a moved Wednesday (2), the moved one (1),
    // an all-day deadline (1), a UTC event (1), a daily thing with COUNT=3 (3), a cancelled event (0)
    CHECK(n == 8);
    int classes = 0, moved = 0, allday = 0;
    for (int i = 0; i < n; i++) {
        if (!strcmp(ev[i].title, "Cálculo, clase")) classes++;   // Jan 4 and 6: Jan 11 skipped, Jan 13 moved
        if (!strcmp(ev[i].title, "Cálculo, clase (movida)")) { moved++; CHECK(ev[i].start == 1799863200); }   // 12:00 in Mexico City, wherever the computer is
        if (!strcmp(ev[i].title, "Cálculo, clase") && i == 0) CHECK(ev[i].start == 1799074800);
        if (ev[i].allday) { allday++; CHECK(!strcmp(ev[i].title, "Entrega: proyecto, parte 1")); When d = when_of(ical_due(&ev[i])); CHECK(d.h == 23 && d.mi == 59); }
        if (!strcmp(ev[i].title, "Llamada")) { CHECK(ev[i].start == 1799604000); }
    }
    CHECK(classes == 2 && moved == 1 && allday == 1);
    for (int i = 1; i < n; i++) CHECK(ev[i - 1].start <= ev[i].start);
    CHECK(ical_events("<html>no</html>", from, to, ev, 64) < 0);
    free(ics);
    test_ical_more();
}

static void test_checks(void) {
    CHECK(file_done(100, true, 101, 5) && !file_done(100, true, 100, 5) && !file_done(100, true, 200, 0) && !file_done(100, false, 200, 5));
    const char *log =
        "0000000000000000000000000000000000000000 aaaa Dani <d@x> 1765000000 -0600\tcommit (initial): primero\n"
        "aaaa bbbb Dani <d@x> 1765000500 -0600\tcheckout: moving from main to tarea\n"
        "bbbb cccc Dani Ayala <d@x> 1765001000 +0100\tcommit: arreglo\n"
        "cccc dddd Dani <d@x> 1765002000 -0600\treset: moving to HEAD~1\n";
    CHECK(gitlog_commit_after(log, 1765000999));
    CHECK(!gitlog_commit_after(log, 1765001000));       // the checkout and reset later do not count
    CHECK(gitlog_commit_after(log, 1764999999));
    CHECK(!gitlog_commit_after("", 0) && !gitlog_commit_after(0, 0));
    char p[600];
    CHECK(git_log_path("C:\\code\\proyecto\\", false, 0, p, sizeof p) && !strcmp(p, "C:\\code\\proyecto\\.git\\logs\\HEAD"));
    CHECK(git_log_path("/Users/dani/p", false, 0, p, sizeof p) && !strcmp(p, "/Users/dani/p/.git/logs/HEAD"));
    CHECK(git_log_path("/Users/dani/p", true, "gitdir: /Users/dani/main/.git/worktrees/p\n", p, sizeof p) && !strcmp(p, "/Users/dani/main/.git/worktrees/p/logs/HEAD"));
    CHECK(git_log_path("/Users/dani/p", true, "gitdir: ../.git/modules/p\n", p, sizeof p) && !strcmp(p, "/Users/dani/p/../.git/modules/p/logs/HEAD"));
    CHECK(!git_log_path("/x", true, "garbage", p, sizeof p));
}

static void test_sprites(void) {
    for (int w = 0; w < WHO_N; w++) for (int a = 0; a < AN_N; a++) { const SprSet *s = spr_anim(w, a); CHECK(s && s->n > 0 && s->w > 0); }
    CHECK(spr_anim(WHO_MISIFUS, AN_ECHADO)->ay > 0);
    CHECK(spr_icon(IC_TIMER)->w > 0);
    CHECK(spr_sit(WHO_MOLLY, EMO_SUENO)->w > 0 && spr_anim(WHO_HIGGS, AN_IRSE)->n == spr_anim(WHO_MISIFUS, AN_IRSE)->n);
    CHECK(spr_sit(WHO_PANPAN, EMO_SORPRESA)->w > 0 && spr_anim(WHO_FELIX, AN_DORMIDO)->n == spr_anim(WHO_MISIFUS, AN_DORMIDO)->n && spr_anim(WHO_PULGA, AN_LLEGAR)->ay == spr_anim(WHO_MISIFUS, AN_LLEGAR)->ay);
    CHECK(spr_sit(WHO_BISCUIT, EMO_CONTENTO)->w > 0 && spr_anim(WHO_BISCUIT, AN_IRSE)->n == spr_anim(WHO_MISIFUS, AN_IRSE)->n && spr_anim(WHO_BISCUIT, AN_ECHADO)->ay == spr_anim(WHO_MISIFUS, AN_ECHADO)->ay);
}

static int konami_run(const int *k, int n) { int s = 0; for (int i = 0; i < n; i++) s = konami_feed(s, k[i]); return s; }
static void test_konami(void) {
    enum { U = KONAMI_UP, D = KONAMI_DOWN, L = KONAMI_LEFT, R = KONAMI_RIGHT, B = KONAMI_B, A = KONAMI_A, X = KONAMI_OTHER };
    int ok[] = { U, U, D, D, L, R, L, R, B, A };          CHECK(konami_run(ok, 10) == KONAMI_DONE);
    int extra_up[] = { U, U, U, U, D, D, L, R, L, R, B, A }; CHECK(konami_run(extra_up, 12) == KONAMI_DONE);
    int noise[] = { X, B, A, U, U, D, D, L, R, L, R, B, A }; CHECK(konami_run(noise, 13) == KONAMI_DONE);
    int wrong[] = { U, U, D, D, L, R, L, R, A, B };       CHECK(konami_run(wrong, 10) != KONAMI_DONE);
    int broken[] = { U, U, D, X, D, L, R, L, R, B, A };   CHECK(konami_run(broken, 11) != KONAMI_DONE);
    int restart[] = { U, U, D, D, L, U, U, D, D, L, R, L, R, B, A }; CHECK(konami_run(restart, 15) == KONAMI_DONE);
}

// ---- the bridge to the browser extension ----
static struct { const char *state; i64 now; int rounds_left_open; unsigned char sent[8192]; int sent_n, writes, seen_writes; } fk;
static int fk_wait(void *c, int ms) { (void)c; (void)ms; fk.now += 1; return fk.rounds_left_open-- > 0 ? 0 : -1; }
static int fk_read(void *c, void *b, int n) { (void)c; (void)b; (void)n; return 0; }
static bool fk_write(void *c, const void *b, int n) { (void)c; if (fk.sent_n + n <= (int)sizeof fk.sent) { memcpy(fk.sent + fk.sent_n, b, (size_t)n); fk.sent_n += n; } fk.writes++; return true; }
static i64 fk_clock(void) { return fk.now; }
static char *fk_read_file(const char *path, size_t *len) {
    if (!strstr(path, BRIDGE_STATE_FILE) || !fk.state) return 0;
    char *b = malloc(strlen(fk.state) + 1); strcpy(b, fk.state); if (len) *len = strlen(b); return b;
}
static bool fk_write_file(const char *path, const char *d, size_t n) { (void)d; (void)n; if (strstr(path, BRIDGE_SEEN_FILE)) fk.seen_writes++; return true; }

static void test_bridge(void) {
    Model m; model_defaults(&m);
    i64 now = at(2027, 1, 13, 10, 0);
    char js[4096];
    CHECK(!should_block_sites(&m, now));
    Task *t = task_add(&m);
    t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now; t->due = at(2027, 1, 13, 20, 0);
    str_copy(t->title, "Ensayo \"final\"", sizeof t->title);
    CHECK(should_block_sites(&m, now));                      // websites do not need a forbidden app
    CHECK(!should_block(&m, now));
    int n = bridge_state(&m, now, 2, js, sizeof js);
    CHECK(n > 0 && n < (int)sizeof js);
    JNode *j = json_parse(js);
    CHECK(j && strstr(js, "\"bloquea\":true") && json_int(j, "pendientes", 0) == 1 && json_int(j, "at", 0) == now);
    CHECK(strstr(js, "\"idioma\":\"es\"") && strstr(js, "\"tareas\":[\"Ensayo \\\"final\\\"\"]") && strstr(js, "\"gato\":\"misifus\""));
    CHECK(json_str(j, "version") && !strcmp(json_str(j, "version"), NM_VERSION));
    json_free(j);
    m.s.pause_until = now + 600;
    bridge_state(&m, now, 1, js, sizeof js);
    CHECK(strstr(js, "\"bloquea\":false") && strstr(js, "\"idioma\":\"en\""));
    m.s.pause_until = 0;
    char small[16]; CHECK(bridge_state(&m, now, 2, small, sizeof small) > 15 && strlen(small) == 15);   // cut, never overrun

    char man[1024];
    bridge_manifest("C:\\Program Files\\Not Meow\\NotMeow.exe", false, man, sizeof man);
    j = json_parse(man); CHECK(j);
    CHECK(strstr(man, "\"path\": \"C:\\\\Program Files\\\\Not Meow\\\\NotMeow.exe\"") && strstr(man, "chrome-extension://" BRIDGE_CHROME_ID "/"));
    json_free(j);
    bridge_manifest("/Applications/Not Meow.app/Contents/MacOS/NotMeow", true, man, sizeof man);
    CHECK(strstr(man, "\"allowed_extensions\": [\"" BRIDGE_FIREFOX_ID "\"]"));

    CHECK(bridge_is_host_arg("chrome-extension://" BRIDGE_CHROME_ID "/"));
    CHECK(bridge_is_host_arg("/Users/d/Library/Application Support/Mozilla/NativeMessagingHosts/dev.daniui.notmeow.json"));
    CHECK(bridge_is_host_arg(BRIDGE_FIREFOX_ID));
    CHECK(!bridge_is_host_arg("--login") && !bridge_is_host_arg("--parent-window=0") && !bridge_is_host_arg("notes.json"));

    unsigned char fr[64]; CHECK(bridge_frame("{\"a\":1}", fr, sizeof fr) == 11 && fr[0] == 7 && fr[1] == 0 && fr[4] == '{');
    CHECK(bridge_frame("{\"a\":1}", fr, 8) == 0);

    char msg[4096];
    bridge_host_message(0, now, msg, sizeof msg);   CHECK(!strcmp(msg, "{\"v\":1,\"app\":false,\"bloquea\":false}"));
    bridge_state(&m, now, 2, js, sizeof js);
    bridge_host_message(js, now + 5, msg, sizeof msg);
    CHECK(!strncmp(msg, "{\"app\":true,\"v\":1,", 18) && strstr(msg, "\"bloquea\":true"));
    j = json_parse(msg); CHECK(j && json_get(j, "app") && json_get(j, "app")->type == J_TRUE); json_free(j);
    bridge_host_message(js, now + BRIDGE_STALE + 1, msg, sizeof msg);
    CHECK(strstr(msg, "\"app\":false") && strstr(msg, "\"bloquea\":false"));   // the app closed: never cover
    bridge_host_message("garbage", now, msg, sizeof msg);   CHECK(strstr(msg, "\"app\":false"));

    // the host: sends the state once, again only when it changes, and leaves when the browser does
    BridgeIO io = { 0, fk_wait, fk_read, fk_write, fk_clock, fk_read_file, fk_write_file };
    memset(&fk, 0, sizeof fk); fk.now = now; fk.state = js; fk.rounds_left_open = 5;
    CHECK(bridge_host("/tmp/nm", &io, 0) == 0);
    CHECK(fk.writes == 1 && fk.seen_writes == 1);
    int len = fk.sent[0] | fk.sent[1] << 8;
    CHECK(len + 4 == fk.sent_n && fk.sent[4] == '{');
    memset(&fk, 0, sizeof fk); fk.now = now; fk.state = js; fk.rounds_left_open = 40;
    bridge_host("/tmp/nm", &io, 0);
    CHECK(fk.writes == 2 && fk.seen_writes == 2);          // went stale after 30 s: one more message
}

// The home list: by day, and only what the filters let through.
static void test_view(void) {
    Model m; model_defaults(&m);
    CHECK(m.s.view_ahead == 7 && m.s.view_back == 1 && !m.s.view_hide_done);
    i64 now = at(2027, 1, 13, 10, 20);
    m.s.day_start = 0; m.s.day_end = 1439;
    Task *late = task_add(&m); late->kind = KIND_DELIVER; late->due = at(2027, 1, 12, 23, 59);           // late: shows today
    Task *soon = task_add(&m); soon->kind = KIND_DELIVER; soon->due = at(2027, 1, 16, 9, 0);              // in 3 days
    Task *far = task_add(&m); far->kind = KIND_DELIVER; far->due = at(2027, 1, 28, 11, 0);                // in 15 days
    Task *plan = task_add(&m); plan->kind = KIND_DELIVER; plan->due = at(2027, 2, 20, 23, 59); plan->plan_at = at(2027, 1, 13, 17, 0);  // planned today
    Task *y = task_add(&m); y->state = ST_DONE; y->done_at = at(2027, 1, 12, 20, 10); y->due = y->done_at;  // done yesterday
    Task *old = task_add(&m); old->state = ST_DONE; old->done_at = at(2027, 1, 3, 12, 0); old->due = old->done_at;
    CHECK(task_day(&m, late, now) == 0 && task_day(&m, soon, now) == 3 && task_day(&m, far, now) == 15);
    CHECK(task_day(&m, plan, now) == 0 && task_day(&m, y, now) == -1 && task_day(&m, old, now) == -10);
    ViewRow r[40]; int hidden = -1;
    int n = task_view(&m, now, r, 40, &hidden);
    // Hoy: late, plan ; +3: soon ; ayer: y   (far and old are left out)
    CHECK(hidden == 2 && n == 7);
    CHECK(r[0].task == -1 && r[0].day == 20270113 && r[1].task == 0 && r[2].task == 3);
    CHECK(r[3].task == -1 && r[3].day == 20270116 && r[4].task == 1);
    CHECK(r[5].task == -1 && r[5].day == 20270112 && r[6].task == 4);
    m.s.view_ahead = VIEW_ALL; m.s.view_back = VIEW_ALL;
    n = task_view(&m, now, r, 40, &hidden);
    CHECK(hidden == 0 && n == 11 && r[n - 1].task == 5 && r[n - 2].task == -1 && r[n - 2].day == 20270103);
    m.s.view_hide_done = true; m.s.view_ahead = 0;
    n = task_view(&m, now, r, 40, &hidden);
    CHECK(hidden == 4 && n == 3);                         // only today, and the late one stays
    // what covers now always shows, however far its due date
    m.s.view_ahead = 0;
    CHECK(task_counts(&m, plan, at(2027, 1, 13, 17, 30)));
    // saved and read back; a value the list does not offer goes back to the default
    m.s.view_ahead = 30; m.s.view_back = 0;
    char *txt = model_write(&m); Model b; model_read(&b, txt); free(txt);
    CHECK(b.s.view_ahead == 30 && b.s.view_back == 0 && b.s.view_hide_done);
    model_read(&b, "[settings]\nview_ahead=5\nview_back=-7\n");
    CHECK(b.s.view_ahead == 7 && b.s.view_back == 1);
}

static void test_update(void) {
    CHECK(version_cmp("0.3.0", "0.2.0") > 0);
    CHECK(version_cmp("v0.2.10", "0.2.9") > 0);
    CHECK(version_cmp("v0.3", "0.3.0") == 0);
    CHECK(version_cmp("0.3.0", "v0.3.1") < 0);
    CHECK(version_cmp("1.0.0-beta", "1.0.0") == 0);
    CHECK(version_cmp("", "0.1.0") < 0);
    CHECK(version_same_series("0.3.0", "v0.3.2"));
    CHECK(!version_same_series("0.3.0", "0.2.0"));
    // SHA-256 test vectors (FIPS 180-2)
    uint8_t h[32]; char hex[65];
    sha256("abc", 3, h); for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    CHECK(!strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    sha256("", 0, h); for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    CHECK(!strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256(two, strlen(two), h); for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    CHECK(!strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    static char mil[1000001]; memset(mil, 'a', 1000000);
    sha256(mil, 1000000, h); for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    CHECK(!strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    // the answer from GitHub
    char *gh = fixture("release_latest.json");
    UpdateInfo u;
    CHECK(update_read(200, gh, "NotMeow.exe", "0.2.0", UPDATE_FILES, &u) == UPD_NEWER);
    CHECK(!strcmp(u.version, "0.3.0"));
    CHECK(!strcmp(u.file, "https://github.com/dani-uiu/not-meow/releases/download/v0.3.0/NotMeow.exe"));
    CHECK(!strcmp(u.sha256, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") && u.size == 3);
    CHECK(!strcmp(u.page, "https://github.com/dani-uiu/not-meow/releases/tag/v0.3.0"));
    CHECK(update_installable(&u));
    CHECK(update_matches(&u, "abc", 3));
    CHECK(!update_matches(&u, "abd", 3));
    CHECK(!update_matches(&u, "abcd", 4));
    CHECK(update_read(200, gh, "NotMeow.exe", "0.3.0", UPDATE_FILES, &u) == UPD_SAME);
    CHECK(update_read(200, gh, "NotMeow.exe", "0.4.0", UPDATE_FILES, &u) == UPD_SAME);
    CHECK(update_read(200, gh, "NotMeow-mac.zip", "0.2.0", UPDATE_FILES, &u) == UPD_NEWER && !update_installable(&u));   // no fingerprint
    CHECK(update_read(200, gh, "otro.exe", "0.2.0", UPDATE_FILES, &u) == UPD_NEWER && !u.file[0]);       // a file from elsewhere is left out
    CHECK(update_read(0, 0, "NotMeow.exe", "0.2.0", UPDATE_FILES, &u) == UPD_NO_NET);
    CHECK(update_read(404, "{\"message\":\"Not Found\"}", "NotMeow.exe", "0.2.0", UPDATE_FILES, &u) == UPD_ODD);
    CHECK(update_read(200, "<html>", "NotMeow.exe", "0.2.0", UPDATE_FILES, &u) == UPD_ODD);
    CHECK(update_read(200, "{\"tag_name\":\"v9.0.0\",\"draft\":true}", "NotMeow.exe", "0.2.0", UPDATE_FILES, &u) == UPD_ODD);
    free(gh);
}

static void test_shop(void) {
    Model m; model_defaults(&m);
    i64 now = at(2027, 1, 13, 10, 0);
    CHECK(m.s.coins == 0);
    Task *t = task_add(&m); t->kind = KIND_DELIVER; t->free = FREE_CANVAS; t->created = now; t->due = now + 3600;
    task_finish(&m, t, HOW_CANVAS, now);
    CHECK(m.s.coins == 10);
    t = task_add(&m); t->kind = KIND_TIME; t->minutes = 50; t->created = now; t->due = now;
    task_finish(&m, t, HOW_TIMER, now);
    CHECK(m.s.coins == 20);
    t = task_add(&m); t->kind = KIND_DELIVER; t->free = FREE_WITNESS; t->created = now; t->due = now;
    task_finish(&m, t, HOW_WITNESS_LATE, now);
    CHECK(m.s.coins == 20);                                // freed by itself: nothing
    t = task_add(&m); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now; t->due = now;
    task_finish(&m, t, HOW_FILE, now); task_finish(&m, t, HOW_FILE, now);
    CHECK(m.s.coins == 30);                                // once per task
    CHECK(coins_add(&m.s, 500, now) == COINS_DAY_MAX - 30 && m.s.coins == COINS_DAY_MAX);   // the day's limit
    CHECK(coins_add(&m.s, 5, now + 3600) == 0);
    CHECK(coins_add(&m.s, 5, at(2027, 1, 14, 9, 0)) == 5 && m.s.coins == COINS_DAY_MAX + 5);  // a new day
    // made and ticked off by hand right away: nothing, unless it came from the calendar or Canvas
    Model h; model_defaults(&h);
    t = task_add(&h); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now - 600; t->due = now + 3600;
    task_finish(&h, t, HOW_BY_HAND, now); CHECK(h.s.coins == 0);
    t = task_add(&h); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now - 600; t->due = now + 3600; str_copy(t->source, "ical:x@20270113", sizeof t->source);
    task_finish(&h, t, HOW_BY_HAND, now); CHECK(h.s.coins == 3);
    t = task_add(&h); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now - 7200; t->due = now + 3600;
    task_finish(&h, t, HOW_BY_HAND, now); CHECK(h.s.coins == 6);
    t = task_add(&h); t->kind = KIND_TIME; t->minutes = 180; t->created = now; t->due = now;
    task_finish(&h, t, HOW_TIMER, now); CHECK(h.s.coins == 6 + COINS_TIMER_MAX);
    // betting: half of what you have, up to the most
    h.s.coins = 15; CHECK(bet_max(&h.s) == 7);
    h.s.coins = 120; CHECK(bet_max(&h.s) == 60);
    h.s.coins = 900; CHECK(bet_max(&h.s) == BET_MAX);
    // buying and wearing
    m.s.coins = 120;
    CHECK(!item_owned(&m.s, ACC_MONO) && worn_acc(&m.s) == -1);
    CHECK(shop_buy(&m.s, ACC_LENTES) == BUY_OK && m.s.coins == 0 && item_owned(&m.s, ACC_LENTES));
    CHECK(shop_buy(&m.s, ACC_LENTES) == BUY_HAVE);
    CHECK(shop_buy(&m.s, ACC_MONO) == BUY_SHORT && m.s.coins == 0);
    CHECK(shop_buy(&m.s, ACC_CORONA) == BUY_STREAK);
    CHECK(!shop_wear(&m.s, ACC_MONO));
    CHECK(shop_wear(&m.s, ACC_LENTES) && worn_acc(&m.s) == ACC_LENTES);
    CHECK(shop_wear(&m.s, ACC_LENTES) && worn_acc(&m.s) == -1);          // a second press takes it off
    m.s.best_streak = 7;
    CHECK(item_owned(&m.s, ACC_MEDALLA) && !item_owned(&m.s, ACC_BIRRETE));
    CHECK(shop_wear(&m.s, ACC_MEDALLA) && worn_acc(&m.s) == ACC_MEDALLA);
    m.s.coins = 260;
    CHECK(shop_buy(&m.s, IT_BED0 + BED_COJIN) == BUY_OK && shop_wear(&m.s, IT_BED0 + BED_COJIN));
    CHECK(worn_bed(&m.s) == BED_COJIN && worn_acc(&m.s) == ACC_MEDALLA);   // a bed and an accessory at once
    // it is saved
    char *txt = model_write(&m); Model back; model_read(&back, txt); free(txt);
    CHECK(back.s.coins == m.s.coins && back.s.owned == m.s.owned && worn_bed(&back.s) == BED_COJIN && worn_acc(&back.s) == ACC_MEDALLA);
    // a work turn that ends with the cat on gives croquetas; an emergency exit in it gives none
    Model w; model_defaults(&w);
    str_copy(w.s.app[0].id, "notepad.exe", sizeof w.s.app[0].id); w.s.apps = 1;
    Block *b = block_add(&w.s); b->days = 0x7F; b->start = 16 * 60; b->end = 19 * 60; b->work = 50; b->rest = 10;
    Task *x = task_add(&w); x->kind = KIND_DELIVER; x->free = FREE_FILE; x->created = at(2027, 1, 13, 9, 0); x->due = at(2027, 1, 20, 23, 59); x->block = b->id;
    CHECK(coins_turns(&w, at(2027, 1, 13, 16, 10)) == 0 && w.s.turn_until == at(2027, 1, 13, 16, 50));
    CHECK(coins_turns(&w, at(2027, 1, 13, 16, 55)) == COINS_TURN && w.s.coins == COINS_TURN && !w.s.turn_until);
    CHECK(coins_turns(&w, at(2027, 1, 13, 16, 58)) == 0);                // the break gives nothing more
    CHECK(coins_turns(&w, at(2027, 1, 13, 17, 5)) == 0 && w.s.turn_until);
    emergency_exit(&w, at(2027, 1, 13, 17, 10));
    CHECK(coins_turns(&w, at(2027, 1, 13, 17, 55)) == 0 && w.s.coins == COINS_TURN);
    CHECK(focus_this_week(&w.s, at(2027, 1, 13, 18, 0)) == 50);            // only the turn that ended
    // ISO weeks, and the focus time of a week
    char wk[10];
    iso_week(at(2027, 1, 13, 10, 0), wk); CHECK(!strcmp(wk, "2027-W02"));
    iso_week(at(2027, 1, 3, 23, 0), wk); CHECK(!strcmp(wk, "2026-W53"));
    iso_week(at(2027, 1, 4, 0, 30), wk); CHECK(!strcmp(wk, "2027-W01"));
    iso_week(at(2026, 12, 31, 12, 0), wk); CHECK(!strcmp(wk, "2026-W53"));
    iso_week(at(2025, 12, 29, 12, 0), wk); CHECK(!strcmp(wk, "2026-W01"));
    Model f; model_defaults(&f);
    Task *tm = task_add(&f); tm->kind = KIND_TIME; tm->minutes = 25; tm->created = at(2027, 1, 13, 9, 0); tm->due = tm->created;
    task_finish(&f, tm, HOW_TIMER, at(2027, 1, 13, 10, 0));
    CHECK(focus_this_week(&f.s, at(2027, 1, 14, 9, 0)) == 25 && focus_this_week(&f.s, at(2027, 1, 18, 9, 0)) == 0);
}

static Task *timer_task(Model *m, i64 start, int minutes) {
    Task *t = task_add(m); t->kind = KIND_TIME; t->free = FREE_TIMER; t->minutes = minutes;
    t->created = t->due = t->timer_started = start;
    return t;
}
static void reload(Model *m) { char *txt = model_write(m); model_read(m, txt); free(txt); }

// A timer that crosses midnight, or that ran out with the app closed.
static void test_midnight(void) {
    static Model m;
    for (int rules_first = 0; rules_first < 2; rules_first++) {      // whichever is called first
        #define TICK(when) do { i64 w_ = (when); if (rules_first) { tick_rules(&m, w_); day_roll(&m, w_); } else { day_roll(&m, w_); tick_rules(&m, w_); } } while (0)
        // 25 minutes from 23:50: still running at midnight
        model_defaults(&m); TICK(at(2027, 1, 12, 9, 0)); m.s.streak = 3;
        Task *t = timer_task(&m, at(2027, 1, 12, 23, 50), 25);
        TICK(at(2027, 1, 13, 0, 0));
        CHECK(t->state == ST_PENDING && m.s.streak == 3 && !m.s.day_bad && !m.s.day_good);
        TICK(at(2027, 1, 13, 0, 15));
        CHECK(t->state == ST_DONE && t->done_at == at(2027, 1, 13, 0, 15) && m.s.day_good && m.s.streak == 3);
        TICK(at(2027, 1, 14, 9, 0)); CHECK(m.s.streak == 4);
        // the same, but nobody looked until 9: it counts for the day it ended
        model_defaults(&m); TICK(at(2027, 1, 12, 9, 0)); m.s.streak = 3;
        t = timer_task(&m, at(2027, 1, 12, 23, 50), 25);
        TICK(at(2027, 1, 13, 9, 0));
        CHECK(t->state == ST_DONE && m.s.streak == 3 && m.s.day_good);
        // it ran out at 20:25 with the app closed
        model_defaults(&m); TICK(at(2027, 1, 12, 9, 0)); m.s.streak = 3;
        t = timer_task(&m, at(2027, 1, 12, 20, 0), 25);
        TICK(at(2027, 1, 13, 9, 0));
        CHECK(t->state == ST_DONE && t->done_at == at(2027, 1, 12, 20, 25) && m.s.streak == 4 && !m.s.day_good && !m.s.day_bad);
        CHECK(m.s.coins == 5 && m.s.coins_day == 20270112);
        // closed for days: Tuesday was good, and so was Wednesday, when the timer ended
        model_defaults(&m); TICK(at(2027, 1, 12, 9, 0)); m.s.day_good = true;
        timer_task(&m, at(2027, 1, 12, 23, 50), 25);
        TICK(at(2027, 1, 16, 9, 0));
        CHECK(m.s.streak == 2 && !m.s.day_good && !m.s.day_bad);
        // one nobody started still breaks it, even next to one that is running
        model_defaults(&m); TICK(at(2027, 1, 12, 9, 0)); m.s.streak = 3;
        t = timer_task(&m, at(2027, 1, 12, 23, 50), 25);
        Task *f = timer_task(&m, at(2027, 1, 12, 10, 0), 25); f->timer_started = 0;
        TICK(at(2027, 1, 13, 0, 0));
        CHECK(f->state == ST_GAVE_UP && t->state == ST_PENDING && m.s.streak == 0);
        #undef TICK
    }
    // croquetas from yesterday do not open the day's limit again
    model_defaults(&m);
    CHECK(coins_add(&m.s, 500, at(2027, 1, 13, 9, 0)) == COINS_DAY_MAX);
    CHECK(coins_add(&m.s, 5, at(2027, 1, 12, 20, 25)) == 0 && coins_add(&m.s, 5, at(2027, 1, 13, 9, 1)) == 0);
    // a clock that was ahead does not close the shop until then
    m.s.coins_day = 20300101; clock_sync(&m.s, at(2027, 1, 13, 10, 0));
    CHECK(coins_add(&m.s, 5, at(2027, 1, 13, 10, 0)) == 0 && coins_add(&m.s, 5, at(2027, 1, 14, 9, 0)) == 5);
}

// Focus minutes count each moment once.
static void test_focus(void) {
    static Model m; model_defaults(&m);
    i64 d = at(2027, 1, 13, 10, 0);
    for (int i = 0; i < 5; i++) timer_task(&m, d, 60);
    tick_rules(&m, d + 3600);
    CHECK(focus_this_week(&m.s, d) == 60);                                   // five at once
    timer_task(&m, d + 1800, 60); reload(&m); tick_rules(&m, d + 5400);
    CHECK(focus_this_week(&m.s, d) == 90 && m.s.spans == 1);                 // half over the others, after saving
    // a timer inside a work turn, and one that sticks out of it
    for (int late = 0; late < 2; late++) {
        model_defaults(&m);
        Block *b = block_add(&m.s); b->days = 0x7F; b->start = 16 * 60; b->end = 17 * 60 + 20; b->work = 50; b->rest = 10;
        Task *x = task_add(&m); x->kind = KIND_DELIVER; x->free = FREE_FILE; x->due = at(2027, 1, 20, 23, 59); x->block = b->id;
        coins_turns(&m, at(2027, 1, 13, 16, 5));
        timer_task(&m, at(2027, 1, 13, 16, late ? 40 : 10), 25);
        tick_rules(&m, at(2027, 1, 13, 16, 36)); coins_turns(&m, at(2027, 1, 13, 16, 36));
        coins_turns(&m, at(2027, 1, 13, 16, 50));
        tick_rules(&m, at(2027, 1, 13, 17, 6));
        CHECK(focus_this_week(&m.s, d) == (late ? 65 : 50));
        // the second turn is cut by the end of the block: 17:00 to 17:20
        coins_turns(&m, at(2027, 1, 13, 17, 6)); reload(&m); coins_turns(&m, at(2027, 1, 13, 17, 20));
        CHECK(focus_this_week(&m.s, d) == (late ? 80 : 70));
    }
    // two blocks one right after the other: both turns count
    model_defaults(&m);
    for (int i = 0; i < 2; i++) {
        Block *b = block_add(&m.s); b->days = 0x7F; b->start = (16 + i) * 60; b->end = b->start + 60; b->rest = 0;
        Task *x = task_add(&m); x->kind = KIND_DELIVER; x->free = FREE_FILE; x->due = at(2027, 1, 20, 23, 59); x->block = b->id;
    }
    coins_turns(&m, at(2027, 1, 13, 16, 0)); coins_turns(&m, at(2027, 1, 13, 17, 0)); coins_turns(&m, at(2027, 1, 13, 18, 0));
    CHECK(focus_this_week(&m.s, d) == 120);
    // seconds are not lost, short pieces inside a long one do not hide the rest, and many pieces still fit
    model_defaults(&m);
    focus_span(&m.s, d, d + 90); focus_span(&m.s, d + 200, d + 290); CHECK(m.s.week_minutes == 3 && m.s.focus_secs == 0);
    focus_span(&m.s, d, d + 600); CHECK(m.s.week_minutes == 10 && m.s.spans == 1);
    for (int i = 0; i < 100; i++) focus_span(&m.s, d + 1000 + i * 120, d + 1060 + i * 120);
    CHECK(m.s.week_minutes == 110 && m.s.spans == SPANS_MAX);
    // broken values
    model_read(&m, "[settings]\nweek=hola\nweek_minutes=-4\nprev_week=2027-W01\nprev_minutes=9\nspan=5\nspan=-9 20\nspan=1 9000000000000000\nspan=900 300\n"
                   "span=700 900\nspan=100 800\nspan=x\nfocus_secs=999\nturn_work=-7\nowed=nada\nbet_week=?\nbet=5\n");
    CHECK(!m.s.week[0] && !m.s.week_minutes && !m.s.prev_week[0] && !m.s.prev_minutes && !m.s.focus_secs && !m.s.turn_work && !m.s.owed[0][0] && !m.s.bet_week[0] && !m.s.bet);
    CHECK(m.s.spans == 1 && m.s.span[0].from == 100 && m.s.span[0].to == 900);
}

// What Sunday left unsent goes to the server before the new week.
static void test_last_week(void) {
    static Model m; char wk[10]; int n;
    model_read(&m, "[settings]\nweek=2027-W02\nweek_minutes=100\nweek_sent=60\n");   // as an older version left it
    m.s.last_day = 20270117;
    timer_task(&m, at(2027, 1, 17, 23, 0), 60);                              // Sunday, until midnight
    timer_task(&m, at(2027, 1, 17, 23, 50), 25);                             // until Monday 0:15
    tick_rules(&m, at(2027, 1, 18, 0, 20)); reload(&m);
    CHECK(!strcmp(m.s.week, "2027-W03") && m.s.week_minutes == 15);
    CHECK(focus_prev_unsent(&m.s) && focus_unsent(&m.s));
    focus_to_send(&m.s, wk, &n); CHECK(!strcmp(wk, "2027-W02") && n == 160);
    // a bet waits for those minutes
    bet_placed(&m.s, "2027-W02", 30, 300);
    CHECK(!bet_due(&m.s, at(2027, 1, 18, 1, 0)));
    CHECK(!focus_answer(&m.s, wk, n, 0) && !focus_answer(&m.s, wk, n, 500) && focus_prev_unsent(&m.s));   // no net: kept
    Model c = m;
    CHECK(focus_answer(&c.s, wk, n, 400) && !focus_prev_unsent(&c.s));       // too late: let go
    CHECK(focus_answer(&m.s, wk, n, 200) && !focus_prev_unsent(&m.s) && bet_due(&m.s, at(2027, 1, 18, 1, 0)));
    focus_to_send(&m.s, wk, &n); CHECK(!strcmp(wk, "2027-W03") && n == 15);
    m.s.week_minutes += 5;                                                   // it grew while the question was on its way
    CHECK(!focus_answer(&m.s, wk, n, 200) && focus_unsent(&m.s) && m.s.week_sent == 15);
    // a clock that was ahead for a moment
    clock_sync(&m.s, at(2027, 3, 1, 9, 0)); CHECK(focus_this_week(&m.s, at(2027, 3, 1, 9, 0)) == 0);
    clock_sync(&m.s, at(2027, 1, 18, 9, 0)); CHECK(focus_this_week(&m.s, at(2027, 1, 18, 9, 0)) == 20 && m.s.week_sent == 15);
}

// A new bet does not lose the ones still to collect.
static void test_bets(void) {
    static Model m;
    model_read(&m, "[settings]\nbet_week=2027-W02\nbet=30\nbet_goal=300\n");
    CHECK(!bet_due(&m.s, at(2027, 1, 17, 12, 0)) && bet_due(&m.s, at(2027, 1, 18, 12, 0)));
    bet_placed(&m.s, "2027-W03", 20, 120); reload(&m);
    CHECK(!strcmp(bet_oldest(&m.s), "2027-W02") && !strcmp(m.s.bet_week, "2027-W03") && m.s.bet == 20 && m.s.bet_goal == 120);
    bet_placed(&m.s, "2027-W07", 10, 60); reload(&m);                        // weeks later, with neither collected
    i64 now = at(2027, 2, 16, 12, 0);
    CHECK(bet_due(&m.s, now) && !strcmp(bet_oldest(&m.s), "2027-W02"));
    bet_collected(&m.s, "2027-W02"); CHECK(bet_due(&m.s, now) && !strcmp(bet_oldest(&m.s), "2027-W03"));
    bet_collected(&m.s, "2027-W03"); CHECK(!bet_due(&m.s, now) && m.s.bet == 10);        // this week's stays
    bet_placed(&m.s, "2027-W08", 10, 60); bets_forget(&m.s);
    CHECK(!bet_oldest(&m.s)[0] && !m.s.bet_week[0] && !m.s.bet);
}

// Lives n seconds from t0 the way the app does, ten at a time, and checks that every minute
// cover_start said exactly when the cat would come. Everything in m falls on tens of seconds.
#define LIVE_MAX (26 * 360)
static int live_starts;                                    // how many arrivals the comparison saw
static void live(const Model *from, i64 t0, int secs, bool sites, int margin, const char *what) {
    static Model m; m = *from;
    static bool on[LIVE_MAX + 1]; static i64 said[LIVE_MAX + 1];
    int n = secs / 10, bad = 0;
    for (int i = 0; i <= n; i++) {
        i64 t = t0 + (i64)i * 10;
        tick_rules(&m, t);
        on[i] = should_block(&m, t) || (sites && should_block_sites(&m, t));
        if (i && on[i] && !on[i - 1]) live_starts++;
        said[i] = i % 6 == 5 ? cover_start(&m, t + 3, margin, sites) : i % 6 ? -1 : cover_start(&m, t, margin, sites);
    }
    for (int i = 0; i + margin / 10 + 1 <= n; i++) {
        if (said[i] < 0) continue;
        i64 now = t0 + (i64)i * 10 + (i % 6 == 5 ? 3 : 0), want = 0;
        for (int k = i + 1; k <= n && !on[i] && !want && t0 + (i64)k * 10 <= now + margin; k++) if (on[k]) want = t0 + (i64)k * 10;
        if (said[i] != want && !bad++) printf("     %s: at +%d said %lld, not %lld\n", what, i * 10, (long long)(said[i] ? said[i] - t0 : 0), (long long)(want ? want - t0 : 0));
    }
    CHECK(!bad);
}
static unsigned dice_s = 7;
static int dice(int n) { dice_s = dice_s * 1103515245u + 12345u; return (int)((dice_s >> 16) % (unsigned)n); }
static Task *notice_task(Model *m, int kind, i64 due) {
    Task *t = task_add(m); t->kind = kind; t->free = kind == KIND_TIME ? FREE_TIMER : FREE_FILE; t->minutes = 25; t->due = due; t->created = due - 86400; return t;
}
static void notice_base(Model *m) { model_defaults(m); str_copy(m->s.app[0].id, "notepad.exe", 160); m->s.apps = 1; }

static void test_notice(void) {
    static Model m, r;
    i64 day = at(2027, 1, 13, 0, 0);                       // a Wednesday
    // a planned time, to the second; nothing when it covers already, is too far, or has nothing to cover
    notice_base(&m);
    Task *t = notice_task(&m, KIND_DELIVER, at(2027, 1, 15, 23, 59)); t->plan_at = at(2027, 1, 13, 17, 0) + 20;
    i64 p = t->plan_at;
    CHECK(cover_start(&m, p - 300, 300, false) == p && cover_start(&m, p - 301, 300, false) == 0 && cover_start(&m, p - 1, 300, false) == p);
    CHECK(cover_start(&m, p, 300, false) == 0 && cover_start(&m, p + 60, 300, false) == 0);
    live(&m, day, 86400, false, 300, "planned");
    m.s.apps = 0;
    CHECK(cover_start(&m, p - 300, 300, false) == 0 && cover_start(&m, p - 300, 300, true) == p);
    live(&m, day, 86400, true, 300, "only websites");
    m.s.apps = 1;
    m.s.pause_until = p + 130;                             // the pause outlasts the plan
    CHECK(cover_start(&m, p - 300, 600, false) == p + 130);
    live(&m, day, 86400, false, 600, "pause");
    m.s.pause_until = 0; t->plan_at = at(2027, 1, 13, 6, 0);   // planned before the hours: the hours decide
    CHECK(cover_start(&m, at(2027, 1, 13, 7, 56), 300, false) == at(2027, 1, 13, 8, 0));
    live(&m, day, 86400, false, 300, "hours");
    // the net before it is due, with seconds
    notice_base(&m); notice_task(&m, KIND_DELIVER, at(2027, 1, 13, 23, 59) + 50);
    CHECK(cover_start(&m, at(2027, 1, 13, 11, 55), 300, false) == at(2027, 1, 13, 11, 59) + 50);
    live(&m, day, 86400, false, 600, "net");
    // a focus task at midnight; yesterday's is over by then, and so is a timer that ends first
    notice_base(&m); m.s.day_start = m.s.day_end = 0;
    notice_task(&m, KIND_TIME, at(2027, 1, 14, 12, 0));
    CHECK(cover_start(&m, at(2027, 1, 13, 23, 55), 300, false) == at(2027, 1, 14, 0, 0));
    live(&m, day + 43200, 86400, false, 300, "focus at midnight");
    notice_base(&m); m.s.day_start = 0; m.s.day_end = 480; m.s.last_day = 20270113;
    notice_task(&m, KIND_TIME, at(2027, 1, 13, 12, 0));
    CHECK(cover_start(&m, at(2027, 1, 13, 23, 55), 300, false) == 0);
    live(&m, day + 43200, 86400, false, 300, "yesterday's focus");
    notice_base(&m); t = notice_task(&m, KIND_TIME, at(2027, 1, 13, 12, 0));
    t->plan_at = at(2027, 1, 13, 17, 0); t->timer_started = t->plan_at - 26 * 60;
    CHECK(cover_start(&m, at(2027, 1, 13, 16, 56), 300, false) == 0);
    t->timer_started += 120;
    CHECK(cover_start(&m, at(2027, 1, 13, 16, 56), 300, false) == t->plan_at);
    // a block: its start, the end of its breaks, and the net after it
    notice_base(&m);
    Block *b = block_add(&m.s); b->days = 0x7F;            // 16:00 to 19:00, 50 and 10
    t = notice_task(&m, KIND_DELIVER, at(2027, 1, 13, 23, 59) + 30); t->block = b->id;
    CHECK(cover_start(&m, at(2027, 1, 13, 15, 55), 300, false) == at(2027, 1, 13, 16, 0) && !cover_after_rest(&m, at(2027, 1, 13, 16, 0)));
    CHECK(cover_start(&m, at(2027, 1, 13, 16, 55), 300, false) == at(2027, 1, 13, 17, 0) && cover_after_rest(&m, at(2027, 1, 13, 17, 0)));
    CHECK(cover_start(&m, at(2027, 1, 13, 18, 55), 300, false) == at(2027, 1, 13, 19, 0));     // over: the net has it
    live(&m, day, 86400, false, 300, "block");
    m.s.day_end = 17 * 60; live(&m, day, 86400, false, 600, "block after hours");
    b->start = 22 * 60; b->end = 1440; live(&m, day + 43200, 86400, false, 600, "block until midnight");
    // when to say it
    notice_base(&m); t = notice_task(&m, KIND_DELIVER, at(2027, 1, 15, 23, 59)); t->plan_at = p = at(2027, 1, 13, 17, 0);
    CHECK(m.s.notice_min == 5);
    CHECK(!notice_due(&m, p - 301, false) && notice_due(&m, p - 300, false) == p && !notice_due(&m, p, false));
    m.s.notice_min = 10; CHECK(notice_due(&m, p - 600, false) == p);
    m.s.notice_min = 0; CHECK(!notice_due(&m, p - 60, false));
    m.s.notice_min = 5; m.s.notice_at = p; reload(&m); t = &m.t[0];
    CHECK(m.s.notice_at == p && !notice_due(&m, p - 200, false));                               // said already, also after opening again
    t->plan_at = p + 60; CHECK(notice_due(&m, p - 200, false) == p + 60);                        // the plan moved
    // a break: only its last minute; something else that starts inside it is said as always
    notice_base(&m); b = block_add(&m.s); b->days = 0x7F;
    t = notice_task(&m, KIND_DELIVER, at(2027, 1, 15, 23, 59)); t->block = b->id;
    p = at(2027, 1, 13, 17, 0);
    CHECK(!notice_due(&m, p - 300, false) && !notice_due(&m, p - 61, false) && notice_due(&m, p - 60, false) == p);
    CHECK(notice_due(&m, at(2027, 1, 13, 15, 55), false) == at(2027, 1, 13, 16, 0));
    t = notice_task(&m, KIND_DELIVER, at(2027, 1, 15, 23, 59)); t->plan_at = p - 120;
    CHECK(notice_due(&m, p - 300, false) == p - 120);
    CHECK(notice_minutes(1000, 1000 - 296) == 5 && notice_minutes(1000, 1000 - 200) == 3 && notice_minutes(1000, 1000 - 57) == 1 && notice_minutes(1000, 1000 - 20) == 0);
    // saving: an old file, and broken values
    model_read(&r, "[settings]\nnet_hours=12\n"); CHECK(r.s.notice_min == 5 && !r.s.notice_at);
    model_read(&r, "[settings]\nnotice_min=7\n"); CHECK(r.s.notice_min == 5);
    model_read(&r, "[settings]\nnotice_min=-10\n"); CHECK(r.s.notice_min == 5);
    r.s.notice_min = 0; reload(&r); CHECK(r.s.notice_min == 0);
    r.s.notice_min = 10; reload(&r); CHECK(r.s.notice_min == 10);
    // everything mixed, by chance (always the same chance)
    for (int k = 0; k < 24; k++) {
        notice_base(&m);
        m.s.apps = dice(4) > 0; m.s.net_hours = 2 + dice(20);
        int h = dice(4);
        if (!h) m.s.day_start = m.s.day_end = 0;
        else { m.s.day_start = dice(1440); m.s.day_end = dice(1440); }
        if (dice(2)) m.s.pause_until = day + dice(8640) * 10;
        for (int i = dice(3); i > 0; i--) {
            b = block_add(&m.s); b->start = dice(1200); b->end = b->start + 30 + dice(1410 - b->start);
            b->work = 5 + dice(60); b->rest = dice(20);
            if (dice(2)) b->days = 0x7F; else b->date = 20270113 + dice(2);
        }
        for (int i = 1 + dice(3); i > 0; i--) {
            bool focus = dice(3) == 0;
            t = notice_task(&m, focus ? KIND_TIME : KIND_DELIVER, focus ? day + 43200 + dice(2) * 86400 : day + dice(3 * 8640) * 10);
            if (m.s.blocks && dice(2)) t->block = m.s.block[dice(m.s.blocks)].id;
            else if (dice(2)) t->plan_at = day + dice(9000) * 10;
            if (focus && dice(3) == 0) t->timer_started = day + dice(8640) * 10;
        }
        char name[24]; snprintf(name, sizeof name, "mixed %d", k);
        live(&m, day, 26 * 3600, dice(2), dice(2) ? 300 : 600, name);
    }
    CHECK(live_starts > 40);                               // the comparison had something to compare
}

// What each day gave, and the summary of a week.
static HistDay hd(const Model *m, int day) {
    for (int i = 0; i < m->s.hists; i++) if (m->s.hist[i].day == day) return m->s.hist[i];
    return (HistDay){ 0 };
}
static void test_history(void) {
    static Model m; Week w; int diff;
    // a timer across midnight is split between its days; it counts as done the day it ended
    model_defaults(&m); tick_rules(&m, at(2027, 1, 12, 9, 0));
    CHECK(m.s.hist_from == 20270112 && !m.s.hists);
    timer_task(&m, at(2027, 1, 12, 23, 50), 25);
    tick_rules(&m, at(2027, 1, 14, 9, 0));                                   // found out days later
    CHECK(hd(&m, 20270112).secs == 600 && hd(&m, 20270113).secs == 900 && m.s.hists == 2);
    CHECK(!hd(&m, 20270112).done && hd(&m, 20270113).done == 1 && hd(&m, 20270113).coins == 5 && !hd(&m, 20270112).coins);
    // each moment counts once, also when the new piece surrounds the counted one, and seconds are kept
    model_defaults(&m); history_open(&m.s, at(2027, 1, 11, 0, 0));
    i64 mid = at(2027, 1, 13, 0, 0);
    focus_span(&m.s, mid - 600, mid + 100); focus_span(&m.s, mid - 1000, mid + 130); focus_span(&m.s, mid - 1000, mid + 130);
    CHECK(hd(&m, 20270112).secs == 1000 && hd(&m, 20270113).secs == 130);
    for (int i = 0; i < 100; i++) focus_span(&m.s, mid + 1000 + i * 120, mid + 1000 + i * 120 + 61);    // more pieces than spans
    CHECK(hd(&m, 20270113).secs == 130 + 6100);
    history_week(&m.s, at(2027, 1, 13, 20, 0), 0, &w);
    CHECK(w.secs / 60 == m.s.week_minutes && m.s.week_minutes == (1000 + 130 + 6100) / 60);             // the same as the groups see
    focus_span(&m.s, mid + 90000, mid + 90000); focus_span(&m.s, mid + 90000, mid + 80000); focus_span(&m.s, -5, 100); focus_span(&m.s, mid, mid + 9 * 86400);
    CHECK(hd(&m, 20270113).secs == 6230 && m.s.hists == 2);
    // across Monday: here by day, there whole to the week where it ends
    model_defaults(&m); history_open(&m.s, at(2027, 1, 4, 0, 0));
    focus_span(&m.s, at(2027, 1, 17, 23, 30), at(2027, 1, 18, 0, 45));
    history_week(&m.s, at(2027, 1, 18, 9, 0), 1, &w); CHECK(w.secs == 1800 && w.d[6].secs == 1800 && w.begun == 7);
    history_week(&m.s, at(2027, 1, 18, 9, 0), 0, &w); CHECK(w.secs == 2700 && w.d[0].secs == 2700 && w.begun == 1 && m.s.week_minutes == 75);
    // across the year, in one week
    model_defaults(&m); history_open(&m.s, at(2026, 12, 21, 0, 0));
    focus_span(&m.s, at(2026, 12, 31, 23, 0), at(2027, 1, 1, 0, 30));
    history_week(&m.s, at(2027, 1, 1, 9, 0), 0, &w);
    CHECK(w.d[0].day == 20261228 && w.d[6].day == 20270103 && w.d[3].secs == 3600 && w.d[4].secs == 1800 && w.begun == 5);
    CHECK(w.secs / 60 == m.s.week_minutes);

    // done, given up, deleted, and what day_roll closes
    model_defaults(&m); tick_rules(&m, at(2027, 1, 11, 9, 0));
    Task *t = task_add(&m); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = at(2027, 1, 11, 9, 0); t->due = at(2027, 1, 20, 9, 0);
    task_finish(&m, t, HOW_FILE, at(2027, 1, 11, 10, 0)); task_finish(&m, t, HOW_FILE, at(2027, 1, 11, 11, 0)); task_give_up(&m, t, at(2027, 1, 11, 12, 0));
    t = task_add(&m); t->kind = KIND_DELIVER; t->created = t->due = at(2027, 1, 11, 9, 0); task_give_up(&m, t, at(2027, 1, 12, 9, 0));
    t = task_add(&m); t->created = at(2027, 1, 12, 9, 0); task_remove(&m, t->id);
    t = timer_task(&m, at(2027, 1, 13, 10, 0), 25); t->timer_started = 0;
    day_roll(&m, at(2027, 1, 16, 9, 0)); tick_rules(&m, at(2027, 1, 16, 9, 1));
    CHECK(hd(&m, 20270111).done == 1 && !hd(&m, 20270111).missed && hd(&m, 20270111).coins == 10);
    CHECK(hd(&m, 20270112).missed == 1 && hd(&m, 20270113).missed == 1 && !hd(&m, 20270116).missed && m.s.hists == 3);
    tick_rules(&m, at(2027, 1, 25, 9, 0)); CHECK(m.n == 0);                    // the tasks are gone, the history is not
    history_week(&m.s, at(2027, 1, 25, 9, 0), 2, &w); CHECK(w.done == 1 && w.missed == 2 && w.coins == 10 && w.any);
    // saved and read back
    HistDay old[HIST_MAX]; memcpy(old, m.s.hist, sizeof old); int from = m.s.hist_from; m.s.hist_told = 20270118;
    reload(&m); CHECK(m.s.hists == 3 && !memcmp(old, m.s.hist, sizeof(HistDay) * 3) && m.s.hist_from == from && m.s.hist_told == 20270118);

    // comparing: the same days of the week before, only when it was all counted
    model_defaults(&m); history_open(&m.s, at(2027, 1, 4, 9, 0));
    focus_span(&m.s, at(2027, 1, 5, 10, 0), at(2027, 1, 5, 11, 0));            // Tuesday, an hour
    focus_span(&m.s, at(2027, 1, 9, 10, 0), at(2027, 1, 9, 13, 0));            // Saturday, three
    focus_span(&m.s, at(2027, 1, 13, 10, 0), at(2027, 1, 13, 10, 45));         // the next Wednesday
    CHECK(history_compare(&m.s, at(2027, 1, 13, 12, 0), 0, &diff) && diff == -15);
    CHECK(history_compare(&m.s, at(2027, 1, 17, 12, 0), 0, &diff) && diff == 45 - 240);
    CHECK(history_compare(&m.s, at(2027, 1, 18, 12, 0), 1, &diff) && diff == 45 - 240);
    CHECK(!history_compare(&m.s, at(2027, 1, 13, 12, 0), 1, &diff));
    m.s.hist_from = 20270105; CHECK(!history_compare(&m.s, at(2027, 1, 13, 12, 0), 0, &diff));
    CHECK(history_back(&m.s, at(2027, 1, 13, 12, 0)) == 1 && history_back(&m.s, at(2027, 1, 6, 12, 0)) == 0);
    CHECK(history_back(&m.s, at(2027, 3, 1, 12, 0)) == 8 && history_back(&m.s, at(2027, 6, 1, 12, 0)) == 0);
    // the news: once a week, only with something to show, also after saving
    CHECK(!history_news(&m.s, at(2027, 1, 10, 23, 59)));                       // the first week is not over
    CHECK(history_news(&m.s, at(2027, 1, 11, 0, 0)) && !history_news(&m.s, at(2027, 1, 11, 0, 1)));
    reload(&m); CHECK(!history_news(&m.s, at(2027, 1, 14, 9, 0)));
    CHECK(!history_news(&m.s, at(2027, 1, 10, 22, 0)) && !history_news(&m.s, at(2027, 1, 11, 9, 0)));   // flew west and came back
    CHECK(history_news(&m.s, at(2027, 1, 20, 9, 0)) && !history_news(&m.s, at(2027, 1, 27, 9, 0)));     // then an empty week

    // a clock that was ahead: nothing is lost, and nothing shows before its day
    tick_rules(&m, at(2030, 5, 1, 9, 0)); focus_span(&m.s, at(2030, 5, 1, 9, 0), at(2030, 5, 1, 10, 0));
    focus_span(&m.s, at(2027, 1, 22, 9, 0), at(2027, 1, 22, 10, 0));
    tick_rules(&m, at(2027, 1, 20, 9, 0));
    history_week(&m.s, at(2027, 1, 20, 9, 0), 0, &w); CHECK(!w.any && w.begun == 3 && !w.d[4].secs);
    history_week(&m.s, at(2027, 1, 20, 9, 0), 1, &w); CHECK(w.secs == 45 * 60);
    CHECK(history_back(&m.s, at(2027, 1, 20, 9, 0)) == 2 && m.s.hist_from == 20270105);
    // a new install with the clock ahead starts counting today
    model_defaults(&m); history_open(&m.s, at(2030, 5, 1, 9, 0)); history_open(&m.s, at(2027, 1, 20, 9, 0)); CHECK(m.s.hist_from == 20270120);

    // full: the oldest days go, and an even older one does not come in
    model_defaults(&m); history_open(&m.s, at(2026, 10, 1, 9, 0));
    for (int i = 0; i < 100; i++) coins_add(&m.s, 1, at(2026, 10, 1 + i, 12, 0));
    CHECK(m.s.hists == HIST_MAX && m.s.hist[HIST_MAX - 1].day == day_key(at(2026, 10, 100, 12, 0)) && m.s.hist[0].day == day_key(at(2026, 10, 38, 12, 0)));
    focus_span(&m.s, at(2026, 10, 1, 9, 0), at(2026, 10, 1, 10, 0));
    CHECK(m.s.hists == HIST_MAX && !hd(&m, 20261001).day && m.s.hist[0].secs == 0);
    reload(&m); CHECK(m.s.hists == HIST_MAX);
    bool sorted = true; for (int i = 1; i < m.s.hists; i++) sorted = sorted && m.s.hist[i - 1].day < m.s.hist[i].day;
    CHECK(sorted);

    // an older file has no history: only its tasks and its last day's croquetas, and only the first time
    model_read(&m, "[settings]\nlast_day=20270112\ncoins=40\ncoins_today=15\ncoins_day=20270112\nweek=2027-W02\nweek_minutes=90\n"
                   "[task]\nid=1\nkind=1\nstate=1\ndone_at=0\n[task]\nid=2\nkind=1\nstate=0\n");
    m.t[0].done_at = at(2027, 1, 12, 10, 0); m.s.hists = 0; m.s.hist_from = 0;
    char *txt = model_write(&m), *cut = strstr(txt, "hist_from="), *end = strstr(cut, "bet=");
    CHECK(!end); end = strstr(cut, "[task]"); memmove(cut, end, strlen(end) + 1);   // as v0.3 would write it
    model_read(&m, txt); free(txt);
    CHECK(m.s.hists == 1 && hd(&m, 20270112).done == 1 && hd(&m, 20270112).coins == 15 && !hd(&m, 20270112).secs && !m.s.hist_from);
    reload(&m); reload(&m); CHECK(hd(&m, 20270112).done == 1 && hd(&m, 20270112).coins == 15);
    tick_rules(&m, at(2027, 1, 13, 9, 0)); CHECK(m.s.hist_from == 20270113 && m.s.week_minutes == 90);
    CHECK(!history_news(&m.s, at(2027, 1, 14, 9, 0)));
    model_read(&m, "[settings]\nstreak=2\n"); history_week(&m.s, at(2027, 1, 13, 9, 0), 0, &w); CHECK(!m.s.hists && !w.any);
    // broken lines
    model_read(&m, "[settings]\nhist_from=20271345\nhist_told=-3\nhist=hola\nhist=\nhist=20270113\nhist=20270113 60 1 0\nhist=20270230 60 1 0 5\nhist=0 60 1 0 5\n"
                   "hist=99999999999999999999 1 1 1 1\nhist=20270114 -5 0 0 0\nhist=20270113 999999999 -1 70000 5\nhist=20270113 60 1 1 1\nhist=20270111 60 1 0 5\n");
    CHECK(!m.s.hist_from && !m.s.hist_told && m.s.hists == 2 && m.s.hist[0].day == 20270111 && m.s.hist[0].secs == 60);
    CHECK(m.s.hist[1].secs == 25 * 3600 && m.s.hist[1].done == 0 && m.s.hist[1].missed == 9999 && m.s.hist[1].coins == 5);
}

// Tasks that repeat.
static Repeat rule_of(int kind, int days) {
    Repeat r; memset(&r, 0, sizeof r);
    str_copy(r.title, "Estudiar", sizeof r.title);
    r.kind = kind; r.free = kind == KIND_TIME ? FREE_TIMER : FREE_FILE; r.minutes = 25; r.due = 18 * 60;
    str_copy(r.path, "C:\\a\\b.txt", sizeof r.path); r.witness_wait = 30; r.plan = -1; r.days = days;
    return r;
}
static int copies(const Model *m, int id, int state) {
    int n = 0;
    for (int i = 0; i < m->n; i++) n += m->t[i].repeat == id && (state < 0 || m->t[i].state == state);
    return n;
}
static void test_repeat(void) {
    static Model m; Repeat r; Task *t;
    // Jan 11, 2027 is a Monday
    model_defaults(&m); m.s.last_day = 20270110;
    r = rule_of(KIND_TIME, 0x3E); int id = repeat_add(&m, &r)->id;
    CHECK(id == 1 && !repeats_due(&m, at(2027, 1, 10, 23, 59)) && !repeat_tick(&m, at(2027, 1, 10, 23, 59)) && !m.n);   // Sunday
    CHECK(day_key(repeat_next(&m.repeat[0], at(2027, 1, 10, 9, 0))) == 20270111);
    CHECK(repeat_tick(&m, at(2027, 1, 11, 0, 0)) && m.n == 1);
    t = &m.t[0];
    CHECK(t->state == ST_PENDING && t->kind == KIND_TIME && t->free == FREE_TIMER && t->minutes == 25 && t->by_rule && t->repeat == id && day_key(t->due) == 20270111 && !t->plan_at && !t->block);
    CHECK(day_key(repeat_next(&m.repeat[0], at(2027, 1, 11, 9, 0))) == 20270112);
    CHECK(!repeat_tick(&m, at(2027, 1, 11, 9, 0)) && m.n == 1);
    reload(&m); CHECK(m.repeats == 1 && m.t[0].repeat == id && m.t[0].by_rule && !repeat_tick(&m, at(2027, 1, 11, 9, 0)) && m.n == 1);
    task_remove(&m, m.t[0].id); reload(&m);                                   // deleted: it does not come back
    CHECK(!repeat_tick(&m, at(2027, 1, 11, 20, 0)) && !m.n);
    CHECK(repeat_tick(&m, at(2027, 1, 12, 8, 0)) && m.n == 1);
    task_finish(&m, &m.t[0], HOW_TIMER, at(2027, 1, 12, 9, 0)); reload(&m);    // done: neither
    CHECK(!repeat_tick(&m, at(2027, 1, 12, 20, 0)) && m.n == 1);
    // yesterday closes before today's is made, and today's does not hurt
    CHECK(repeat_tick(&m, at(2027, 1, 13, 0, 0)) && m.s.last_day == 20270113 && m.s.streak == 1 && !m.s.day_bad);
    CHECK(copies(&m, id, ST_PENDING) == 1);
    // the app closed from Wednesday to the next Tuesday: only Tuesday's
    CHECK(repeat_tick(&m, at(2027, 1, 19, 10, 0)) && copies(&m, id, ST_PENDING) == 1 && m.s.streak == 0 && !m.s.day_bad);
    for (int i = 0; i < m.n; i++) CHECK(m.t[i].state != ST_PENDING || day_key(m.t[i].due) == 20270119);
    // done on Tuesday, then closed over days it repeats on: the streak stays
    for (int i = 0; i < m.n; i++) if (m.t[i].state == ST_PENDING) task_finish(&m, &m.t[i], HOW_TIMER, at(2027, 1, 19, 11, 0));
    CHECK(repeat_tick(&m, at(2027, 1, 22, 10, 0)) && m.s.streak == 1 && copies(&m, id, ST_PENDING) == 1);

    // a time task that does not fit before midnight is not made, and nothing is lost
    model_defaults(&m); m.s.streak = 4; m.s.last_day = 20270111;
    r = rule_of(KIND_TIME, 0x7F); repeat_add(&m, &r);
    CHECK(day_key(repeat_next(&m.repeat[0], at(2027, 1, 11, 23, 36))) == 20270112);
    CHECK(repeat_tick(&m, at(2027, 1, 11, 23, 36)) && !m.n);
    CHECK(repeat_tick(&m, at(2027, 1, 12, 23, 35)) && m.n == 1 && m.s.streak == 4);
    // its timer runs past midnight: it ends by itself next to the new one
    m.t[0].timer_started = at(2027, 1, 12, 23, 50);
    CHECK(repeat_tick(&m, at(2027, 1, 13, 0, 1)) && copies(&m, 1, ST_PENDING) == 2);
    tick_rules(&m, at(2027, 1, 13, 0, 15)); CHECK(m.t[0].state == ST_DONE && copies(&m, 1, ST_PENDING) == 1);

    // a delivery: its hour, the plan, and the hour that passed
    model_defaults(&m); m.s.streak = 4; m.s.last_day = 20270111;
    r = rule_of(KIND_DELIVER, 0x7F); r.plan = 16 * 60; repeat_add(&m, &r);
    CHECK(repeat_tick(&m, at(2027, 1, 11, 18, 0)) && !m.n && !m.s.day_bad);     // too late for today: skipped
    CHECK(!repeat_tick(&m, at(2027, 1, 11, 18, 1)));
    CHECK(repeat_tick(&m, at(2027, 1, 12, 17, 0)) && m.n == 1 && m.s.streak == 4);
    t = &m.t[0]; CHECK(t->due == at(2027, 1, 12, 18, 0) && t->plan_at == at(2027, 1, 12, 16, 0) && t->created == at(2027, 1, 12, 17, 0) && !strcmp(t->path, "C:\\a\\b.txt"));
    CHECK(task_counts(&m, t, at(2027, 1, 12, 17, 0)));                         // the planned hour passed: it counts now
    // not done: late until the next one comes, and only ever one of them
    tick_rules(&m, at(2027, 1, 13, 0, 0)); CHECK(m.t[0].state == ST_PENDING && m.s.streak == 0);
    CHECK(repeat_tick(&m, at(2027, 1, 13, 0, 0)) && m.n == 2 && m.t[0].state == ST_GAVE_UP && !m.s.day_bad);
    CHECK(repeat_tick(&m, at(2027, 1, 14, 19, 0)) && copies(&m, 1, ST_PENDING) == 1);     // skipped for the hour: the late one stays
    for (int d = 15; d < 30; d++) { repeat_tick(&m, at(2027, 1, d, 9, 0)); CHECK(copies(&m, 1, ST_PENDING) == 1); }
    CHECK(m.n < 6);
    // yesterday's waits for its witness: it is not taken away
    model_defaults(&m); m.s.last_day = 20270112; m.s.witnesses = 1;
    r = rule_of(KIND_DELIVER, 0x7F); r.free = FREE_WITNESS; r.due = 1439; repeat_add(&m, &r);
    repeat_tick(&m, at(2027, 1, 12, 9, 0)); m.t[0].witness_asked = at(2027, 1, 12, 23, 50);
    CHECK(repeat_tick(&m, at(2027, 1, 13, 0, 1)) && copies(&m, 1, ST_PENDING) == 2);
    tick_rules(&m, at(2027, 1, 13, 0, 20)); CHECK(m.t[0].how == HOW_WITNESS_LATE && copies(&m, 1, ST_PENDING) == 1);

    // stopping keeps today's, pending as it was
    int today = copies(&m, 1, ST_PENDING), all = m.n;
    CHECK(pending_now(&m, at(2027, 1, 13, 20, 0)) == 1);
    repeat_remove(&m, 1);
    CHECK(!m.repeats && m.n == all && today == 1 && !copies(&m, 1, -1) && pending_now(&m, at(2027, 1, 13, 20, 0)) == 1);
    CHECK(!repeat_tick(&m, at(2027, 1, 14, 9, 0)));

    // no room for more tasks: it is made later the same day
    model_defaults(&m); m.s.last_day = 20270111;
    r = rule_of(KIND_TIME, 0x7F); repeat_add(&m, &r);
    while ((t = task_add(&m))) { t->state = ST_PENDING; t->kind = KIND_DELIVER; t->due = at(2027, 6, 1, 9, 0); }
    CHECK(!repeats_due(&m, at(2027, 1, 11, 9, 0)) && !repeat_tick(&m, at(2027, 1, 11, 9, 0)) && m.repeat[0].last == 0);
    task_remove(&m, 1); CHECK(repeat_tick(&m, at(2027, 1, 11, 10, 0)) && copies(&m, 1, ST_PENDING) == 1);
    // no room for more rules
    while (m.repeats < REPEATS_MAX) CHECK(repeat_add(&m, &r) != 0);
    CHECK(!repeat_add(&m, &r)); reload(&m); CHECK(m.repeats == REPEATS_MAX && m.repeat[REPEATS_MAX - 1].id == REPEATS_MAX);

    // a clock that was a year ahead does not leave it asleep; one day back (a flight west) does not repeat it
    model_defaults(&m); m.s.last_day = 20270111;
    r = rule_of(KIND_TIME, 0x7F); repeat_add(&m, &r)->last = 20280111;
    CHECK(day_key(repeat_next(&m.repeat[0], at(2027, 1, 11, 9, 0))) == 20270111);
    CHECK(repeat_tick(&m, at(2027, 1, 11, 9, 0)) && m.n == 1 && m.repeat[0].last == 20270111);
    repeat_tick(&m, at(2027, 1, 12, 0, 30)); int k = m.n;
    CHECK(!repeat_tick(&m, at(2027, 1, 11, 23, 30)) && !repeat_tick(&m, at(2027, 1, 12, 0, 30)) && m.n == k);

    // one a day, on its day and hour, through both changes of the clock
    model_defaults(&m); m.s.last_day = 20270301;
    r = rule_of(KIND_DELIVER, 0x7F); r.due = 150; r.plan = 90; repeat_add(&m, &r);
    int made = 0, wrong = 0, ids = 0;
    for (i64 h = at(2027, 3, 1, 0, 0); h < at(2027, 11, 30, 0, 0); h += 1800) {
        if (!repeat_tick(&m, h)) continue;
        t = &m.t[m.n - 1];
        if (t->id == ids || day_key(t->due) != day_key(h) || day_key(t->plan_at) != day_key(h) || copies(&m, 1, ST_PENDING) != 1) wrong++;
        ids = t->id; made++;
    }
    CHECK(made == 274 && !wrong);

    // witnesses and blocks used by a rule
    model_defaults(&m); m.s.witnesses = 3; str_copy(m.s.witness[2].name, "Ana", 48);
    int bk = block_add(&m.s)->id; block_add(&m.s);
    r = rule_of(KIND_DELIVER, 0x7F); r.free = FREE_WITNESS; r.witness = 2; r.block = bk; repeat_add(&m, &r);
    t = task_add(&m); t->witness = 2;
    witness_remove(&m, 0); CHECK(m.s.witnesses == 2 && m.repeat[0].witness == 1 && m.t[0].witness == 1 && !strcmp(m.s.witness[1].name, "Ana"));
    witness_remove(&m, 7); CHECK(m.s.witnesses == 2);
    m.s.last_day = 20270111; repeat_tick(&m, at(2027, 1, 11, 9, 0)); CHECK(m.t[1].block == bk && m.t[1].witness == 1);
    block_remove(&m, bk); CHECK(!m.repeat[0].block && !m.t[1].block);
    repeat_tick(&m, at(2027, 1, 12, 9, 0)); CHECK(m.t[m.n - 1].repeat == 1 && !m.t[m.n - 1].block && !m.t[m.n - 1].plan_at);

    // saving: every field, an older file, and a broken one
    model_defaults(&m); m.s.witnesses = 2; bk = block_add(&m.s)->id;
    r = (Repeat){ 0, "Leer\ncap=1", KIND_DELIVER, FREE_WITNESS, 45, 1000, "", 1, 60, -1, bk, 0x15, 0 }; repeat_add(&m, &r)->last = 20270111;
    r = rule_of(KIND_TIME, 0x41); r.plan = 0; repeat_add(&m, &r);
    static Model was; was = m; reload(&m);
    CHECK(m.repeats == 2 && !memcmp(m.repeat, was.repeat, sizeof(Repeat) * 2));
    model_read(&m, "[settings]\nstreak=2\n[task]\nid=3\ntitle=x\nkind=1\nfree=1\n");
    CHECK(!m.repeats && m.n == 1 && !m.t[0].repeat && !m.t[0].by_rule);
    model_read(&m, "[settings]\n[task]\nid=3\nrepeat=9\n"
        "[repeat]\nid=2\nkind=0\nfree=77\nminutes=99999\ndays=255\nplan=5000\nblock=8\nwitness=6\nwitness_wait=-1\nlast=-4\n"
        "[repeat]\nid=2\nkind=5\nfree=1\npath=a\ndue=-9\nplan=900\ndays=2\n"
        "[repeat]\nid=3\nkind=1\nfree=1\npath=a\ndue=600\nplan=700\ndays=2\n"
        "[repeat]\nid=4\nkind=1\nfree=2\ndays=2\n[repeat]\nid=5\nkind=1\nfree=1\ndays=2\n[repeat]\nid=6\nkind=1\nfree=4\ndays=2\n[repeat]\nid=7\nkind=0\ndays=0\n");
    CHECK(m.repeats == 3 && !m.t[0].repeat);                                   // Canvas, no file, no witness, no days: dropped
    CHECK(m.repeat[0].id == 2 && m.repeat[0].free == FREE_TIMER && m.repeat[0].minutes == 25 && m.repeat[0].days == 0x7F && m.repeat[0].plan == -1);
    CHECK(!m.repeat[0].block && !m.repeat[0].witness && m.repeat[0].witness_wait == 30 && !m.repeat[0].last);
    CHECK(m.repeat[1].id == 1 && m.repeat[1].kind == KIND_DELIVER && m.repeat[1].due == 1439 && m.repeat[1].plan == 900);
    CHECK(m.repeat[2].id == 3 && m.repeat[2].plan == -1);
}

// The rules, the summary and the notice together: what only shows once the three meet.
static void test_v04(void) {
    static Model m, b; model_defaults(&m);
    i64 sun = time_of(2027, 1, 10, 9, 0, 0), mon = time_of(2027, 1, 11, 9, 0, 0);
    tick_rules(&m, sun);
    Repeat r; memset(&r, 0, sizeof r);
    str_copy(r.title, "Tarea", sizeof r.title); str_copy(r.path, "C:/x.txt", sizeof r.path);
    r.kind = KIND_DELIVER; r.free = FREE_FILE; r.due = 1439; r.plan = 17 * 60; r.days = 0x7F;
    repeat_add(&m, &r); CHECK(repeat_tick(&m, sun) && m.n == 1);
    // the notice sees the one the rule made
    m.s.apps = 1; str_copy(m.s.app[0].id, "x.exe", sizeof m.s.app[0].id);
    CHECK(notice_due(&m, time_of(2027, 1, 10, 16, 56, 0), false) == time_of(2027, 1, 10, 17, 0, 0));
    // Sunday's was not done: closed when Monday's comes, and it counts once, on Sunday, in last week
    CHECK(repeat_tick(&m, mon));
    CHECK(!repeat_tick(&m, mon + 60)); tick_rules(&m, mon + 120);
    Week w; history_week(&m.s, mon, 1, &w); CHECK(w.missed == 1 && w.d[6].missed == 1);
    history_week(&m.s, mon, 0, &w); CHECK(w.missed == 0);
    // all of it survives saving
    char *txt = model_write(&m); model_read(&b, txt); free(txt);
    CHECK(b.repeats == 1 && b.s.notice_min == 5 && b.s.hists == m.s.hists && !repeat_tick(&b, mon + 180));
    history_week(&b.s, mon, 1, &w); CHECK(w.missed == 1);
}

int main(int argc, char **argv) {
    snprintf(dir, sizeof dir, "%s", argc > 1 ? argv[1] : "tests/fixtures");
    test_totp(); test_rules(); test_blocks(); test_streak(); test_save(); test_json(); test_canvas(); test_ical(); test_checks(); test_sprites(); test_konami(); test_bridge(); test_view(); test_update(); test_shop(); test_midnight(); test_focus(); test_last_week(); test_bets(); test_notice(); test_history(); test_repeat();
    test_v04();
    printf("%d checks, %d failed\n", runs, fails);
    return fails != 0;
}
