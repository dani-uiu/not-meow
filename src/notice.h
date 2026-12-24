// Knowing a little before when the cat will lie down, to say it in time.
#pragma once
#include "nm.h"

#define NOTICE_REST 60             // seconds of warning when a block's break ends, whatever the setting says

// When will the cat start covering? The first second in (now, now + margin], or 0
// when it is covering already or will not start by then. It asks should_block at
// the moments something can change, so it never has rules of its own.
// sites: the browser extension is there, so should_block_sites counts too.
i64 cover_start(const Model *m, i64 now, int margin, bool sites);
// Is that moment the end of a block's break?
bool cover_after_rest(const Model *m, i64 at);
// The arrival to announce right now, or 0. Follows Settings.notice_min, waits until the
// last minute of a break, and stays quiet about Settings.notice_at, the last one told.
i64 notice_due(const Model *m, i64 now, bool sites);
// How many minutes are left, rounded. 0: less than half a minute.
int notice_minutes(i64 at, i64 now);
bool notice_choice_ok(int min);    // 0 (off), 5 or 10
