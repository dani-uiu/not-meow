// Runs app_selftest on Linux against tests/fake_canvas.py, asking with the curl
// program. The real apps use WinHTTP and NSURLSession; this checks the shared side.
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../src/plat.h"

uint32_t plat_ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
i64 plat_now(void) { return (i64)time(0); }
const char *plat_data_dir(void) { return "build"; }
char *plat_read_file(const char *path, size_t *len) { (void)path; (void)len; return 0; }
bool plat_write_file(const char *p, const char *d, size_t l) { (void)p; (void)d; (void)l; return true; }
bool plat_stat(const char *p, bool *d, i64 *m, i64 *s) { (void)p; (void)d; (void)m; (void)s; return false; }
void plat_random(uint8_t *o, int n) { for (int i = 0; i < n; i++) o[i] = (uint8_t)rand(); }
static HttpResp last; static int last_id;
static int ask2(const char *method, const char *url, const char *bearer, const char *accept, const char *body) {
    char cmd[4000], bodyf[128] = "";
    if (body) { FILE *f = fopen("build/post-body.json", "w"); if (f) { fputs(body, f); fclose(f); } strcpy(bodyf, "-H 'Content-Type: application/json' --data-binary @build/post-body.json"); }
    snprintf(cmd, sizeof cmd, "curl -s -L -m 20 -X %s -H 'Accept: %s' %s %s%s%s -w '\\n%%{http_code}' '%s'", method, accept, bodyf, bearer ? "-H 'Authorization: Bearer " : "", bearer ? bearer : "", bearer ? "'" : "", url);
    FILE *p = popen(cmd, "r");
    size_t cap = 1 << 16, n = 0; char *b = malloc(cap);
    while (p && !feof(p)) { if (n + 4096 > cap) b = realloc(b, cap *= 2); n += fread(b + n, 1, 4096, p); }
    if (p) pclose(p);
    b[n] = 0;
    char *nl = 0;                                      // the last newline: files can hold zeros
    for (size_t i = n; i-- > 0;) if (b[i] == '\n') { nl = b + i; break; }
    last.status = nl ? atoi(nl + 1) : 0;
    if (nl) *nl = 0;
    last.body = b; last.len = nl ? (size_t)(nl - b) : n;
    return ++last_id;
}
int plat_http_get(const char *url, const char *bearer) { return ask2("GET", url, bearer, "application/json", 0); }
int plat_http_download(const char *url) { return ask2("GET", url, 0, "application/octet-stream", 0); }
int plat_http_send(const char *m, const char *url, const char *bearer, const char *body) { return ask2(m, url, bearer, "application/json", body); }
bool plat_update_place_ok(void) { return false; }
bool plat_install_update(const char *d, size_t l) { (void)d; (void)l; return false; }
bool plat_main_visible(void) { return false; }
bool plat_http_take(int id, HttpResp *r) { if (id != last_id) return false; *r = last; return true; }
void plat_open_url(const char *u) { (void)u; }
const char *plat_browser(void) { const char *b = getenv("NOTMEOW_BROWSER"); return b ? b : "firefox"; }
void plat_choose_path(int p, bool f) { (void)p; (void)f; }
char *plat_clipboard(void) { return 0; }
int plat_running_apps(AppRef *o, int cap) { (void)o; (void)cap; return 0; }
bool plat_app_from_path(const char *p, AppRef *o) { (void)p; (void)o; return false; }
void plat_autostart(bool on) { (void)on; }
int plat_ui_lang(void) { return 2; }
void plat_show_main(void) {}
void plat_hide_main(void) {}
void plat_minimize_main(void) {}
void plat_quit(void) {}
void plat_sleep(int ms) { usleep((useconds_t)ms * 1000); }
const char *plat_self_id(void) { return "notmeow"; }
void plat_bridge_register(void) {}
void plat_notify(const char *t, const char *x) { (void)t; (void)x; }

int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "--groups")) {
        int g = app_groups_selftest(argv[2]);
        FILE *l = fopen("build/groups-selftest.txt", "r"); char line[200];
        while (l && fgets(line, sizeof line, l)) fputs(line, stdout);
        if (l) fclose(l);
        return g;
    }
    int f = app_selftest(argc > 1 ? argv[1] : "http://127.0.0.1:8765");
    char *t = 0; size_t n = 0; FILE *l = fopen("build/selftest.txt", "r");
    if (l) { if (getdelim(&t, &n, 0, l) < 0) t = 0; fclose(l); if (t) fputs(t, stdout); free(t); }
    return f;
}
