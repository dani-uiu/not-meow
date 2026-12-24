// What each day gave, and the summary of a week. All of it stays on this computer.
//
// Focus here is split by day at midnight, while Settings.week_minutes (what the
// groups see) gives time that crosses Monday's midnight whole to the week where it
// ends. So those two weeks can differ from week_minutes by that piece. week_minutes
// also carries the seconds left over from the week before, up to one minute more.
// Any other week adds up to the same minutes.
#pragma once
#include "nm.h"

#define HIST_WEEKS 8               // how many weeks back you can look

// The first time (a new install, or an older version's file) it notes the day the
// history starts. day_roll calls it.
void history_open(Settings *s, i64 now);
// You focused from .. to: adds the part no counted span has yet. Call before span_put.
void history_focus(Settings *s, i64 from, i64 to);
void history_coins(Settings *s, int n, i64 now);
void history_task(Settings *s, const Task *t);       // one that was just done, or closed as not done

typedef struct {
    HistDay d[7];                  // Monday to Sunday; the days to come are empty
    int begun;                     // how many of them have begun: 1..7, today is the last one in this week
    int secs, done, missed, coins;
    bool any;                      // something was noted
} Week;
void history_week(const Settings *s, i64 now, int back, Week *w);   // back: 0 this week, 1 the one before...
int history_back(const Settings *s, i64 now);                       // the oldest week worth looking at
// Focus minutes more (or less) than the week before it, over the same days. False
// when the history does not cover that whole week.
bool history_compare(const Settings *s, i64 now, int back, int *diff);
// True once for each week that ended with something in it: its summary is ready.
bool history_news(Settings *s, i64 now);

// Saving: one line per day.
void history_line(const HistDay *d, char *out, int cap);
void history_read(Settings *s, const char *line);    // a line that is not right is left out
void history_repair(Model *m, bool older);           // older: the file comes from a version with no history
