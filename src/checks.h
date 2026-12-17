// The checks that read your own files: a file you had to save, a commit you
// had to make. The reading is passed in, so the tests can use plain text.
#pragma once
#include "nm.h"

// A file counts once it was saved after the task was made and is not empty.
bool file_done(i64 created, bool exists, i64 mtime, i64 size);
// Lines of .git/logs/HEAD: is there a commit made after `after`?
bool gitlog_commit_after(const char *log, i64 after);
// Where HEAD's log is, given the repository folder and, if .git is a file
// (worktrees, submodules), what that file says. Returns false if it cannot tell.
bool git_log_path(const char *repo, bool dotgit_is_file, const char *dotgit_text, char *out, int cap);
