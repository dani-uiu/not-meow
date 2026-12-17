#include "checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool file_done(i64 created, bool exists, i64 mtime, i64 size) { return exists && size > 0 && mtime > created; }

// A line looks like: <old> <new> Name <mail> 1765900000 -0600\tcommit: message
// "commit (initial):", "commit (amend):" and "commit (merge):" count too. Checkouts and resets do not.
bool gitlog_commit_after(const char *log, i64 after) {
    if (!log) return false;
    for (const char *p = log; *p; ) {
        const char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        const char *tab = memchr(p, '\t', l);
        if (tab && !strncmp(tab + 1, "commit", 6)) {
            // the time is the second-to-last word before the tab
            const char *q = tab;
            while (q > p && q[-1] == ' ') q--;
            while (q > p && q[-1] != ' ') q--;            // timezone
            while (q > p && q[-1] == ' ') q--;
            const char *num_end = q;
            while (q > p && q[-1] >= '0' && q[-1] <= '9') q--;
            if (q < num_end) {
                long long t = strtoll(q, 0, 10);
                if (t > after) return true;
            }
        }
        p = e ? e + 1 : p + l;
    }
    return false;
}

bool git_log_path(const char *repo, bool dotgit_is_file, const char *dotgit_text, char *out, int cap) {
    char r[PATH_MAX_NM]; str_copy(r, repo, sizeof r);
    size_t n = strlen(r);
    while (n && (r[n - 1] == '/' || r[n - 1] == '\\')) r[--n] = 0;
    if (!n) return false;
    char sep = strchr(r, '\\') ? '\\' : '/';
    if (!dotgit_is_file) { snprintf(out, (size_t)cap, "%s%c.git%clogs%cHEAD", r, sep, sep, sep); return true; }
    if (!dotgit_text || strncmp(dotgit_text, "gitdir:", 7)) return false;
    char g[PATH_MAX_NM]; const char *v = dotgit_text + 7;
    while (*v == ' ') v++;
    str_copy(g, v, sizeof g);
    size_t gl = strlen(g);
    while (gl && (g[gl - 1] == '\n' || g[gl - 1] == '\r' || g[gl - 1] == ' ')) g[--gl] = 0;
    bool absolute = g[0] == '/' || g[0] == '\\' || (g[0] && g[1] == ':');
    if (absolute) snprintf(out, (size_t)cap, "%s%clogs%cHEAD", g, sep, sep);
    else snprintf(out, (size_t)cap, "%s%c%s%clogs%cHEAD", r, sep, g, sep, sep);
    return true;
}
