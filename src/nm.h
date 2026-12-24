// Not Meow: the shared model. Tasks, settings and the rules that decide when
// the cat lies on your forbidden apps. No operating system calls in here, so
// the tests can run it anywhere.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef int64_t i64;

enum { KIND_TIME, KIND_DELIVER };
enum { FREE_TIMER, FREE_FILE, FREE_CANVAS, FREE_COMMIT, FREE_WITNESS, FREE_N };
enum { ST_PENDING, ST_DONE, ST_GAVE_UP };
// How a task got done, for the history and the streak.
enum { HOW_NONE, HOW_TIMER, HOW_FILE, HOW_CANVAS, HOW_COMMIT, HOW_WITNESS, HOW_WITNESS_LATE, HOW_BY_HAND };

#define TITLE_MAX 120
#define PATH_MAX_NM 520
#define URL_MAX 400

typedef struct {
    int id;
    char title[TITLE_MAX];
    int kind, free;            // KIND_*, FREE_*
    int state, how;            // ST_*, HOW_*
    i64 created, due, done_at; // unix seconds; due: deadline (delivery) or the day it belongs to (time)
    int minutes;               // KIND_TIME
    i64 timer_started;         // 0 until you press Start
    char path[PATH_MAX_NM];    // FREE_FILE: the file; FREE_COMMIT: the repository folder
    i64 canvas_course, canvas_assignment;
    int witness;               // index into Settings.witness
    int witness_wait;          // minutes before the cat gives up waiting for the witness
    i64 witness_asked;         // 0 until you ask
    char source[96];           // "canvas:123:456", "ical:<uid>@<yyyymmdd>" or ""
    i64 plan_at;               // when you plan to do it; 0: not planned
    int block;                 // the work block it belongs to (its id); 0: none
    int repeat;                // the rule it belongs to (Repeat.id); 0: it does not repeat
    bool by_rule;              // the rule made it, not you just now: it cannot be deleted as a mistake
} Task;

// A task that repeats on some days of the week: what each day's task is like (repeat.h).
#define REPEATS_MAX 20
typedef struct {
    int id;
    char title[TITLE_MAX];
    int kind, free;            // KIND_*, FREE_* (never FREE_CANVAS: those arrive by themselves)
    int minutes;               // KIND_TIME
    int due;                   // KIND_DELIVER: minutes after midnight
    char path[PATH_MAX_NM];
    int witness, witness_wait;
    int plan, block;           // when you do it: minutes after midnight (-1: no hour), or a block's id (0: none)
    int days;                  // bit 0 Sunday ... bit 6 Saturday, like Block.days
    int last;                  // yyyymmdd of the last day it took care of
} Repeat;

// A work block: a stretch of time with some tasks in it. It works in turns:
// work minutes, then a break, then work again. The cat covers in the work turns
// while one of its tasks is pending, and leaves you alone in the breaks.
#define BLOCKS_MAX 12
typedef struct {
    int id;
    char name[40];
    int days;                  // weekly: bit 0 Sunday ... bit 6 Saturday
    int date;                  // only once, that day (yyyymmdd); then days is 0
    int start, end;            // minutes after midnight, the same day, start < end
    int work, rest;            // minutes of each turn; rest 0: no breaks
} Block;
enum { PH_OUT, PH_WORK, PH_REST };

#define WITNESS_MAX 8
typedef struct { char name[48]; char secret[40]; } Witness;   // secret in base32

#define APPS_MAX 32
typedef struct { char id[160]; char name[80]; } AppRef;      // id: exe name on Windows, bundle id on Mac

typedef struct { i64 from, to; } Span;
#define SPANS_MAX 32
#define OWED_MAX 4
typedef struct { int day, secs, done, missed, coins; } HistDay;   // day: yyyymmdd; secs: of focus
#define HIST_MAX 63                                 // this week and the 8 before it

typedef struct {
    int who;                   // WHO_* (Luna only once unlocked)
    int day_start, day_end;    // minutes after midnight; the cat only works inside
    int net_hours;             // deliveries nobody planned start counting this many hours before they are due
    int notice_min;            // say it this many minutes before the cat comes: 0 (never), 5 or 10 (notice.h)
    i64 notice_at;             // the last arrival already said
    AppRef app[APPS_MAX]; int apps;
    char canvas_url[URL_MAX];  // https://school.instructure.com
    char canvas_token[200];
    char ical_url[URL_MAX];
    Witness witness[WITNESS_MAX]; int witnesses;
    int streak, best_streak;
    bool luna, luna_seen;      // unlocked / the welcome was shown
    int last_day;              // yyyymmdd of the last day the streak looked at
    bool day_good, day_bad;    // today so far: something got done / something failed
    int lang;                  // 0 automatic, 1 English, 2 Spanish
    i64 pause_until;           // after an emergency exit the cat steps aside until then
    bool canvas_import;        // bring Canvas assignments in by themselves
    bool autostart;            // open when you sign in
    Block block[BLOCKS_MAX]; int blocks; int next_block;
    int view_ahead, view_back; // the home list: how many days ahead and back it shows (VIEW_ALL: no limit)
    bool view_hide_done;       // the home list leaves out what is done or was given up
    bool update_ask;           // new versions: only tell, do not install by itself
    i64 update_checked;        // the last time GitHub answered about new versions
    int coins;                 // croquetas to spend in the shop
    int coins_today, coins_day;   // what today gave so far, and which day that is (yyyymmdd)
    unsigned owned;            // shop items bought, one bit each (shop.h)
    int wear, bed;             // what the cat wears and sleeps on: item + 1, 0 nothing
    i64 turn_until;            // the work turn the cat is in ends then (for its croquetas); 0: none
    int turn_work;             // how many minutes that turn really lasts, for the week's focus time
    // groups (groups.h): your account on the groups server and your group
    char my_name[32];          // what your friends see
    char token[72];            // "<id>.<secret>" from the server; "" until you join or make a group
    char group_code[8], group_name[32];
    char week[10];             // the ISO week the focus minutes are for, like 2027-W02
    int week_minutes;          // focus this week: timers that ran out and work turns that ended
    int week_sent;             // what the server already has
    char prev_week[10];        // the week before that one, for what the server does not have yet
    int prev_minutes, prev_sent;
    Span span[SPANS_MAX]; int spans;   // the focus time already counted: sorted, never touching each other
    int focus_secs;            // counted seconds that do not make a whole minute yet
    char owed[OWED_MAX][10];   // weeks of older bets still to collect, oldest first ("" none)
    char bet_week[10];         // the week of your last bet, until it is collected ("" none)
    int bet, bet_goal;         // croquetas put in, minutes promised
    // the weekly summary (history.h)
    HistDay hist[HIST_MAX]; int hists;   // the days that had something, oldest first
    int hist_from;             // yyyymmdd: the day it started counting (0: not yet)
    int hist_told;             // yyyymmdd: the Monday of the last week whose summary was announced
} Settings;

#define TASKS_MAX 200
typedef struct {
    Settings s;
    Task t[TASKS_MAX]; int n;
    int next_id;
    Repeat repeat[REPEATS_MAX]; int repeats;
} Model;

// ---- time ------------------------------------------------------------------
typedef struct { int y, mo, d, h, mi, s, wday; } When;     // local time, mo 1..12, wday 0 = Sunday
When when_of(i64 t);
i64 time_of(int y, int mo, int d, int h, int mi, int s);    // local wall time -> unix
int day_key(i64 t);                                         // yyyymmdd, local
i64 day_start_of(i64 t);                                    // local midnight

// ---- tasks -----------------------------------------------------------------
void model_defaults(Model *m);
Task *task_add(Model *m);                                   // zeroed, with an id; null when full
Task *task_find(Model *m, int id);
void task_remove(Model *m, int id);
Task *task_by_source(Model *m, const char *source);

// Blocks. Which turn a block is in at time now; *until gets when that turn ends.
int block_phase(const Block *b, i64 now, i64 *until);
// The same, and when that turn started.
int block_turn(const Block *b, i64 now, i64 *from, i64 *until);
// Is there any work time of this block left between from and to?
bool block_ahead(const Block *b, i64 from, i64 to);
Block *block_find(const Settings *s, int id);
Block *block_add(Settings *s);                              // zeroed, with an id; null when full
void block_remove(Model *m, int id);                        // its tasks go back to unplanned
void witness_remove(Model *m, int i);                       // the ones after it move down, also where they are used
// A block that is in a work turn now with something pending in it (null: none).
const Block *block_working(const Model *m, i64 now);
// A block that is in a break now with something still pending in it (null: none).
const Block *block_resting(const Model *m, i64 now, i64 *until);
// From when does this task count? (0: it will not count by itself, it waits for its block)
i64 task_from(const Model *m, const Task *t);

// Does this task keep the cat on your apps right now?
// Planned: from its planned time. In a block: in the block's work turns.
// Neither: a delivery counts only in its last hours (Settings.net_hours), a
// time task all of its day. A block with no work time left before the task is
// due falls back to that net, so nothing is forgotten.
bool task_counts(const Model *m, const Task *t, i64 now);
// How many tasks count right now (pending and due soon enough).
int pending_now(const Model *m, i64 now);
bool in_hours(const Settings *s, i64 now);
// The one question the platform asks: should forbidden apps be covered?
bool should_block(const Model *m, i64 now);

// Marks a task done (or given up) and keeps the day's record.
void task_finish(Model *m, Task *t, int how, i64 now);
void task_give_up(Model *m, Task *t, i64 now);
void emergency_exit(Model *m, i64 now);
// Call often. Closes the days that ended and moves the streak. A timer that ran out
// on one of those days is done, and counts for the day it ran out; one still
// running is left alone.
void day_roll(Model *m, i64 now);   // the streak; Luna comes only from the Konami code
// The Konami code (up up down down left right left right B A) unlocks Luna.
// Feed it one key at a time; it returns the new step, and KONAMI_DONE when the code is complete.
enum { KONAMI_OTHER, KONAMI_UP, KONAMI_DOWN, KONAMI_LEFT, KONAMI_RIGHT, KONAMI_B, KONAMI_A };
#define KONAMI_DONE 10
int konami_feed(int step, int key);
// Time tasks whose timer ran out, witness waits that expired. Closes the day first (day_roll).
void tick_rules(Model *m, i64 now);

// ---- the home list ---------------------------------------------------------
// Tasks grouped by day: today first (with anything late), then the days ahead,
// then the days before, newest first. A task's day: today when it counts now or
// is late; else the day you planned it for, or the day it is due. Something done
// goes on the day it was done. Settings.view_* choose what shows; what counts now
// and what is late always shows, so the cat never covers for a task you cannot see.
#define VIEW_ALL (-1)
typedef struct { int day, task; } ViewRow;      // day: yyyymmdd; task: index into Model.t, -1 for a day's heading
int task_day(const Model *m, const Task *t, i64 now);   // days from today (negative: before)
// Fills rows (headings and tasks) and returns how many; *hidden gets how many tasks the filters leave out.
int task_view(const Model *m, i64 now, ViewRow *rows, int cap, int *hidden);
bool view_choice_ok(int days);                  // 0, 1, 7, 30 or VIEW_ALL

// ---- saving ----------------------------------------------------------------
// Text, one "key=value" per line, sections in [brackets].
char *model_write(const Model *m);                          // malloc'd
void model_read(Model *m, const char *text);

// ---- small helpers ---------------------------------------------------------
void str_copy(char *dst, const char *src, size_t cap);
bool str_starts(const char *s, const char *prefix);
int parse_hhmm(const char *s);                              // "9:30", "21:05" -> minutes, -1 if not
