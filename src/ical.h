// Calendar links (iCal / .ics), like the secret address Google Calendar gives.
// Reads the events between two moments, with simple repeats expanded.
#pragma once
#include "nm.h"

typedef struct { char uid[96]; char title[TITLE_MAX]; i64 start, end; bool allday; } CalEvent;

// Events that start between from and to, sorted by start. Returns how many.
int ical_events(const char *text, i64 from, i64 to, CalEvent *out, int cap);
// A due moment for a task made from an event: all-day events count until 23:59.
i64 ical_due(const CalEvent *e);
