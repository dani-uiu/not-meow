// Tasks that repeat on some days of the week. A rule (Repeat, in nm.h) makes one
// ordinary task on each of its days, once that day arrives. From then on that
// task follows the same rules as any other.
//
// - Only today's is ever made: days the app was closed leave nothing behind.
// - A day is settled once (Repeat.last): deleting or finishing today's does not
//   bring it back.
// - When a day can no longer be met, it is skipped and nothing is lost: a
//   delivery whose hour passed, or a time task that does not fit before midnight.
//   A planned hour that passed is not a reason: the task counts right away.
// - Yesterday's delivery that was not done stays late, like any other, until the
//   next one is made: then it is closed as not done. Its day already counted
//   against the streak, today does not. One waiting for its witness, or with its
//   timer running, is left to end by itself.
#pragma once
#include "nm.h"

Repeat *repeat_find(const Model *m, int id);
Repeat *repeat_add(Model *m, const Repeat *like);    // a copy with its own id; null when full
void repeat_remove(Model *m, int id);                // stops repeating; the tasks it made stay
// Makes today's task when it is time. Null when there is none to make (or no room: it stays for later).
Task *repeat_make(Model *m, Repeat *r, i64 now);
// Is there a task to make now? Look at the files of the tasks before repeat_tick,
// so that one saved in time is not closed as not done.
bool repeats_due(const Model *m, i64 now);
// Call often. Closes the days that ended first (tick_rules), then makes today's.
// Returns true when something changed.
bool repeat_tick(Model *m, i64 now);
// Noon of the next day it makes a task (today when it is still to be made).
i64 repeat_next(const Repeat *r, i64 now);
// After reading: fixes what a hand edit may have broken. A rule that could never
// make a task you can finish (no days, Canvas, no file) is dropped.
void repeats_repair(Model *m);
