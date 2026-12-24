// The extension's helper on Linux, for the browser checks in the automatic build.
// It is the same host code the Mac uses. Two extra modes stand in for the app:
//   host_posix --state blocking|triki|free|old DIR   writes navegador.json the way the app does
//                                     (triki: blocking, with Tiki as the cat)
//   host_posix --manifest EXE DIR              writes the Chrome manifest into DIR
//   host_posix --manifest-firefox EXE DIR      the same for Firefox
// Started by a browser (any other arguments), it is the host and reads NOTMEOW_DIR.
#include "../src/bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static i64 now_s(void) { return (i64)time(0); }
static char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1); size_t got = fread(b, 1, (size_t)n, f); b[got] = 0; fclose(f);
    if (len) *len = got;
    return b;
}
static bool write_file(const char *path, const char *d, size_t n) {
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE *f = fopen(tmp, "wb"); if (!f) return false;
    bool ok = fwrite(d, 1, n, f) == n; ok = fclose(f) == 0 && ok;
    return ok && rename(tmp, path) == 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "--state")) {
        Model m; model_defaults(&m);
        i64 now = now_s();
        m.s.day_start = 0; m.s.day_end = 1439;
        if (!strcmp(argv[2], "triki")) m.s.who = 1;   // Tiki (key "triki")
        if (strcmp(argv[2], "free")) {
            Task *t = task_add(&m);
            t->kind = KIND_DELIVER; t->free = FREE_FILE; t->created = now - 60; t->due = now + 3600;
            str_copy(t->title, "Reporte de laboratorio", sizeof t->title);
        }
        char js[4096], p[800];
        int n = bridge_state(&m, !strcmp(argv[2], "old") ? now - 120 : now, 2, js, sizeof js);
        snprintf(p, sizeof p, "%s/" BRIDGE_STATE_FILE, argv[3]);
        return write_file(p, js, (size_t)n) ? 0 : 1;
    }
    if (argc == 4 && (!strcmp(argv[1], "--manifest") || !strcmp(argv[1], "--manifest-firefox"))) {
        char js[4096], p[800];
        int n = bridge_manifest(argv[2], !strcmp(argv[1], "--manifest-firefox"), js, sizeof js);
        snprintf(p, sizeof p, "%s/" BRIDGE_NAME ".json", argv[3]);
        return write_file(p, js, (size_t)n) ? 0 : 1;
    }
    for (int i = 1; i < argc; i++) if (bridge_is_host_arg(argv[i])) {
        const char *dir = getenv("NOTMEOW_DIR");
        return bridge_host_stdio(dir && dir[0] ? dir : ".", now_s, read_file, write_file);
    }
    fprintf(stderr, "usage: see the top of tests/host_posix.c\n");
    return 2;
}
