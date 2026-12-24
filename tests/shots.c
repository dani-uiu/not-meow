#define _POSIX_C_SOURCE 200809L
// Draws every screen of the main window and a covered window into pictures,
// with a pretend platform, so the screens can be looked at without Windows or a Mac.
#include "../src/plat.h"
#include "../src/sprites.h"
#include "../src/shop.h"
#include "../src/repeat.h"
#include "../src/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

static i64 fake_now = 0;
static uint32_t fake_ticks = 123456;             // moves only when a check moves it
uint32_t plat_ticks(void) { return fake_ticks; }
i64 plat_now(void) { return fake_now; }
const char *plat_data_dir(void) { return "build/shots"; }
char *plat_read_file(const char *path, size_t *len) { (void)path; (void)len; return 0; }
bool plat_write_file(const char *p, const char *d, size_t l) { (void)p; (void)d; (void)l; return true; }
static const char *fake_file; static i64 fake_mtime;   // the one file that exists, when a check needs it
bool plat_stat(const char *p, bool *d, i64 *m, i64 *s) { bool ok = fake_file && !strcmp(p, fake_file); *d = false; *m = ok ? fake_mtime : 0; *s = ok ? 10 : 0; return ok; }
void plat_random(uint8_t *o, int n) { for (int i = 0; i < n; i++) o[i] = (uint8_t)(i * 37 + 11); }
int plat_http_get(const char *u, const char *b) { (void)u; (void)b; return 0; }
bool plat_http_take(int id, HttpResp *r) { (void)id; (void)r; return false; }
int plat_http_download(const char *u) { (void)u; return 0; }
int plat_http_send(const char *m, const char *u, const char *b, const char *d) { (void)m; (void)u; (void)b; (void)d; return 0; }
bool plat_update_place_ok(void) { return true; }
bool plat_install_update(const char *d, size_t l) { (void)d; (void)l; return false; }
bool plat_main_visible(void) { return true; }
void plat_open_url(const char *u) { (void)u; }
const char *plat_browser(void) { const char *b = getenv("NOTMEOW_BROWSER"); return b ? b : "firefox"; }
void plat_choose_path(int p, bool f) { (void)p; (void)f; }
char *plat_clipboard(void) { return 0; }
int plat_running_apps(AppRef *o, int cap) {
    const char *n[] = { "Discord", "Steam", "Spotify", "Google Chrome", "Visual Studio Code", "Roblox" };
    int k = 0; for (; k < 6 && k < cap; k++) { snprintf(o[k].id, 160, "%s.exe", n[k]); snprintf(o[k].name, 80, "%s", n[k]); }
    return k;
}
bool plat_app_from_path(const char *p, AppRef *o) { (void)p; (void)o; return false; }
void plat_autostart(bool on) { (void)on; }
static int lang = 2;
int plat_ui_lang(void) { return lang; }
void plat_show_main(void) {}
void plat_hide_main(void) {}
void plat_minimize_main(void) {}
void plat_quit(void) {}
void plat_sleep(int ms) { (void)ms; }
const char *plat_self_id(void) { return "notmeow.exe"; }
void plat_bridge_register(void) {}
static char told[200]; static int tells;               // the last notification, and how many
void plat_notify(const char *title, const char *text) { snprintf(told, sizeof told, "%s|%s", title, text); tells++; }

void app_debug_screen(int s, int task);
void app_debug_witness(const char *name);
Model *app_debug_model(void);
void app_debug_welcome(int step);
void app_debug_block(int id);
void app_debug_update(const char *version, int state, bool now_pressed);
void app_debug_friends(bool in_group);
void app_debug_calendar(const char *ics, i64 now);
void app_debug_new(const char *title, int kind, int free_, int days, int plan);

static void save(const Canvas *c, const char *name, int S) {
    char p[300]; snprintf(p, sizeof p, "build/shots/%s.ppm", name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6 %d %d 255\n", c->w * S, c->h * S);
    for (int y = 0; y < c->h * S; y++) for (int x = 0; x < c->w * S; x++) {
        u32 v = c->px[(y / S) * c->w + x / S]; int a = v >> 24;
        // over a grey checker so transparency shows
        int bg = ((x / 8 + y / 8) & 1) ? 0x88 : 0x99;
        unsigned char px[3] = { (unsigned char)((((v >> 16) & 255) * a + bg * (255 - a)) / 255), (unsigned char)((((v >> 8) & 255) * a + bg * (255 - a)) / 255), (unsigned char)(((v & 255) * a + bg * (255 - a)) / 255) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}
static Input none(void) { Input in; memset(&in, 0, sizeof in); in.mx = in.my = -1; return in; }
static void click(Canvas *c, int x, int y) {
    Input p = none(), after = none(); p.mx = x; p.my = y; p.pressed = p.down = true;
    app_frame(c, &p); app_frame(c, &after);
}
// Is this text on the picture, whole and in this colour?
static bool shows(const Canvas *c, const char *s, u32 col) {
    int w = text_w(s); bool found = false;
    Canvas t = canvas_new(w, FONT_H); clear(&t, 0); text(&t, s, 0, 0, col);
    for (int y = 0; y + FONT_H <= c->h && !found; y++) for (int x = 0; x + w <= c->w && !found; x++) {
        found = true;
        for (int i = 0; i < w * FONT_H && found; i++) found = (t.px[i] == col) == (c->px[(y + i / w) * c->w + x + i % w] == col);
    }
    canvas_free(&t);
    return found;
}
static int bad;
static void check(bool ok, const char *what) { if (!ok) { printf("FAIL (%s) %s\n", lang == 2 ? "es" : "en", what); bad++; } }
#define L(es, en) (lang == 2 ? (es) : (en))

// Giving up on a task that counts takes the same minute as the emergency exit.
static void give_up_checks(Canvas *c, Model *m, const char *sfx) {
    static Model keep; keep = *m;
    i64 keep_now = fake_now; fake_now = time_of(2027, 1, 13, 10, 20, 0);
    const char *link = L("Rendirme con esta", "Give up on this one"), *sure = L("Toca otra vez: cuenta como no hecha", "Tap again: counts as not done");
    const char *w60 = L("Espera 60 segundos...", "Wait 60 seconds..."), *w1 = L("Espera 1 segundos...", "Wait 1 seconds...");
    const int late = 5, ahead = 4, bx = 20, by = APP_H - 20;
    Input in = none(); char n[64];
    m->s.who = WHO_BISCUIT;
    check(task_counts(m, task_find(m, late), fake_now) && !task_counts(m, task_find(m, ahead), fake_now), "the tasks these checks need");
    app_debug_screen(1, late); app_frame(c, &in);
    check(shows(c, link, INK), "give up: the link");
    click(c, bx, by);
    check(shows(c, w60, MUTED), "give up: the first click starts the wait");
    click(c, bx, by);
    check(task_find(m, late)->state == ST_PENDING, "give up: a second click right away does nothing");
    fake_ticks += 18000; app_frame(c, &in);
    snprintf(n, sizeof n, "44-rendirse-espera-%s", sfx); save(c, n, 2);
    fake_ticks += 41000; click(c, bx, by);
    check(task_find(m, late)->state == ST_PENDING && shows(c, w1, MUTED), "give up: still waiting after 59 seconds");
    // leaving the screen, or looking at another task, starts over
    app_debug_screen(0, 0); app_frame(c, &in); fake_ticks += 5000;
    app_debug_screen(1, late); app_frame(c, &in);
    check(shows(c, link, INK), "give up: leaving starts over");
    click(c, bx, by); fake_ticks += 30000;
    app_debug_screen(1, ahead); app_frame(c, &in); fake_ticks += 60000;
    app_debug_screen(1, late); app_frame(c, &in);
    check(shows(c, link, INK), "give up: another task starts over");
    click(c, bx, by);
    check(shows(c, w60, MUTED), "give up: the new wait is a whole minute");
    fake_ticks += 60000; app_frame(c, &in);
    check(shows(c, sure, CREAM), "give up: the red button after the wait");
    check(task_find(m, late)->state == ST_PENDING, "give up: the wait alone does not give up");
    snprintf(n, sizeof n, "45-rendirse-listo-%s", sfx); save(c, n, 2);
    click(c, bx, by);
    check(task_find(m, late)->state == ST_GAVE_UP, "give up: the red button gives up");
    // one that does not count yet, and one just made, are still two clicks
    app_debug_screen(1, ahead); app_frame(c, &in); click(c, bx, by);
    check(shows(c, sure, CREAM), "give up: no wait when it does not count");
    click(c, bx, by);
    check(task_find(m, ahead)->state == ST_GAVE_UP, "give up: two clicks when it does not count");
    *m = keep; m->s.who = WHO_BISCUIT; task_find(m, late)->created = fake_now - 60;
    app_debug_screen(1, late); app_frame(c, &in); click(c, bx, by); click(c, bx, by);
    check(!task_find(m, late), "a task just made is deleted in two clicks");
    *m = keep; fake_now = keep_now;
}

// A tick of the app at that moment, far enough from the last one to look for the cat's arrival.
static void tick_at(i64 t) { fake_now = t; fake_ticks += 6000; app_tick(); }
// The notification before the cat comes, through app_tick; and its setting.
static void notice_checks(Canvas *c, Model *m, const char *sfx) {
    static Model keep; keep = *m;
    i64 keep_now = fake_now, p = time_of(2027, 1, 13, 17, 0, 0);
    Input in = none(); char n[64];
    model_defaults(m); m->s.apps = 1; str_copy(m->s.app[0].id, "discord.exe", 160); str_copy(m->s.app[0].name, "Discord", 80);
    Task *t = task_add(m); str_copy(t->title, "Ensayo", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_FILE; t->due = p + 3 * 86400; t->plan_at = p;
    tells = 0;
    tick_at(p - 310); check(tells == 0, "notice: not yet");
    tick_at(p - 298); check(tells == 1 && !strncmp(told, L("El gato llega en 5 minutos|", "The cat comes in 5 minutes|"), 27), "notice: 5 minutes");
    tick_at(p - 290); tick_at(p - 60); check(tells == 1, "notice: only once");
    t->plan_at = p + 60; tick_at(p); check(tells == 2 && strstr(told, L("en 1 minuto|", "in 1 minute|")), "notice: the plan moved, 1 minute");
    t->plan_at = p + 200; tick_at(p + 20); check(tells == 3 && strstr(told, L("en 3 minutos|", "in 3 minutes|")), "notice: the minutes really left");
    t->plan_at = p + 600; tick_at(p + 900); check(tells == 3, "notice: nothing when it woke up covered");
    t->plan_at = p + 1200; m->s.notice_min = 0; tick_at(p + 1000); check(tells == 3, "notice: turned off");
    m->s.notice_min = 5; m->s.apps = 0; tick_at(p + 1010); check(tells == 3, "notice: nothing to cover");
    m->s.apps = 1; tick_at(p + 1020); check(tells == 4, "notice: something to cover again");
    app_debug_screen(3, 0); app_frame(c, &in); app_frame(c, &in);
    Input wheel = none(); wheel.mx = 100; wheel.my = 200; wheel.wheel = -110;
    app_frame(c, &wheel); app_frame(c, &in);
    check(shows(c, L("Avisar antes de que llegue el gato", "Tell me before the cat comes"), MUTED), "notice: the setting");
    snprintf(n, sizeof n, "46-ajustes-aviso-%s", sfx); save(c, n, 2);
    *m = keep; fake_now = keep_now;
}

// The week's summary: a week under way, a full one, an empty one, and the ways in.
static void week_checks(Canvas *c, Model *m, const char *sfx) {
    static Model keep; keep = *m;
    i64 keep_now = fake_now; Input in = none(); char n[64];
    const HistDay two[] = { { 20270104, 5400, 2, 0, 17 }, { 20270105, 1500, 1, 1, 5 }, { 20270106, 8100, 3, 0, 25 }, { 20270107, 0, 0, 0, 0 },
                            { 20270108, 36900, 4, 0, 60 }, { 20270109, 40, 0, 0, 0 }, { 20270110, 3600, 1, 0, 12 },
                            { 20270111, 7200, 2, 0, 20 }, { 20270112, 3000, 1, 1, 10 }, { 20270113, 4500, 1, 0, 12 }, { 20270116, 9000, 5, 0, 30 } };   // the last one is still to come
    memcpy(m->s.hist, two, sizeof two); m->s.hists = sizeof two / sizeof *two; m->s.hist_from = 20261201; m->s.hist_told = 0;
    m->s.who = WHO_BISCUIT; m->s.owned = 1u << ACC_LENTES; m->s.wear = ACC_LENTES + 1; m->s.streak = 3; m->s.best_streak = 12;
    fake_now = time_of(2027, 1, 13, 10, 20, 0);
    app_debug_screen(0, 0); app_frame(c, &in); app_frame(c, &in);
    snprintf(n, sizeof n, "46-inicio-semana-%s", sfx); save(c, n, 2);
    click(c, 74, 30);                                             // the streak opens it
    check(shows(c, L("4 h 5 min de enfoque", "4 h 5 min of focus"), INK), "week: this week's total, without the days to come");
    check(shows(c, L("5 min menos que de lunes a miércoles de la semana pasada.", "5 min less than Monday to Wednesday of last week."), MUTED), "week: next to the same days");
    snprintf(n, sizeof n, "47-semana-en-curso-%s", sfx); save(c, n, 2);
    click(c, 18, 47);                                             // the week before
    check(shows(c, L("Semana pasada · 4 ene - 10 ene", "Last week · Jan 4 - Jan 10"), INK) && shows(c, "10 h 15", INK) && shows(c, "<1 min", INK), "week: last week");
    snprintf(n, sizeof n, "48-semana-llena-%s", sfx); save(c, n, 2);
    click(c, 18, 47); check(shows(c, L("Semana pasada · 4 ene - 10 ene", "Last week · Jan 4 - Jan 10"), INK), "week: nothing older");
    click(c, APP_W - 18, 47); check(shows(c, L("Esta semana · 11 ene - 17 ene", "This week · Jan 11 - Jan 17"), INK), "week: and forward again");
    // with no streak the link by the name still opens it; nothing noted yet
    m->s.hists = 0; m->s.streak = 0; m->s.best_streak = 0; m->s.hist_from = 20270113;
    app_debug_screen(0, 0); app_frame(c, &in); app_frame(c, &in);
    snprintf(n, sizeof n, "49-inicio-sin-racha-%s", sfx); save(c, n, 2);
    click(c, 160, 16);
    check(shows(c, L("Aún no hay datos de esta semana.", "There is no data for this week yet."), MUTED), "week: empty");
    snprintf(n, sizeof n, "50-semana-vacia-%s", sfx); save(c, n, 2);
    // the day after updating: the days nobody counted say so
    m->s.hist[0] = (HistDay){ 20270112, 0, 1, 0, 10 }; m->s.hist[1] = (HistDay){ 20270113, 1500, 1, 0, 5 }; m->s.hists = 2;
    app_debug_screen(14, 0); app_frame(c, &in);
    check(shows(c, L("Los días se cuentan desde el mié 13 ene.", "Days are counted since Wed Jan 13."), MUTED), "week: since when it counts");
    snprintf(n, sizeof n, "51-semana-recien-actualizada-%s", sfx); save(c, n, 2);
    // Monday: said once, and it opens on the week it talks about
    memcpy(m->s.hist, two, sizeof two); m->s.hists = 10; m->s.hist_from = 20261201; m->n = 0; m->s.last_day = 20270117;
    fake_now = time_of(2027, 1, 18, 9, 0, 0); fake_ticks += 6000;
    const char *news = L("Ya está el resumen de tu semana", "Last week's summary is ready. Open");
    app_debug_screen(3, 0); app_tick(); app_frame(c, &in); check(!m->s.hist_told, "week: not said on another screen");
    app_debug_screen(0, 0); app_tick(); app_frame(c, &in);
    check(m->s.hist_told == 20270111 && shows(c, news, CREAM), "week: the news");
    snprintf(n, sizeof n, "52-semana-aviso-%s", sfx); save(c, n, 2);
    fake_ticks += 6000; app_tick(); app_frame(c, &in); check(!shows(c, news, CREAM), "week: said once");
    click(c, 160, 16); check(shows(c, L("Semana pasada · 11 ene - 17 ene", "Last week · Jan 11 - Jan 17"), INK), "week: opens on the one announced");
    app_debug_screen(14, 0); app_frame(c, &in); check(shows(c, L("Esta semana · 18 ene - 24 ene", "This week · Jan 18 - Jan 24"), INK), "week: then on this one");
    *m = keep; fake_now = keep_now;
}

// Tasks that repeat: the form with everything it can show, the task, Settings and stopping one.
static void repeat_checks(Canvas *c, Model *m, const char *sfx) {
    static Model keep; keep = *m;
    i64 keep_now = fake_now; fake_now = time_of(2027, 1, 13, 10, 20, 0);      // a Wednesday
    Input in = none(); char n[80], b[160];
    const char *it = L("Se repite cada semana", "Repeats every week");
    const char *kinds[] = { "tiempo", "archivo", "canvas", "commit", "testigo" }, *plans[] = { "sin-planear", "hora", "bloque" };
    for (int bare = 0; bare < 2; bare++) {                                    // without blocks and witnesses, their words are the longest
        if (bare) { m->s.blocks = 0; m->s.witnesses = 0; m->s.day_end = 12 * 60; }
        for (int f = 0; f < 5; f++) for (int p = 0; p < 3; p++) for (int rep = 0; rep < 2; rep++) {
            app_debug_new(L("Estudiar", "Study"), f ? KIND_DELIVER : KIND_TIME, f, rep ? 0x3E : 0, p);
            app_frame(c, &in); app_frame(c, &in);
            check(shows(c, it, INK) == (f != FREE_CANVAS), "repeat: offered for all but Canvas");
            check(shows(c, L("Guardar", "Save"), CREAM), "repeat: Save is whole");
            check(shows(c, L("Cuándo la haces", "When you will do it"), MUTED), "repeat: the plan's title is whole");
            snprintf(n, sizeof n, "50-repetir%s-%s-%s-%s-%s", bare ? "-vacio" : "", kinds[f], plans[p], rep ? "si" : "no", sfx); save(c, n, 2);
        }
    }
    *m = keep; m->repeats = 0;
    // made with clicks: turn it on, drop Friday, save
    app_debug_new(L("Estudiar", "Study"), KIND_TIME, FREE_FILE, 0, 0); app_frame(c, &in);
    int before = m->n;
    click(c, 17, 137); click(c, 12 + 4 * 34 + 10, 160); click(c, 60, APP_H - 20);
    check(m->repeats == 1 && m->repeat[0].days == 0x1E && m->n == before + 1, "repeat: made from the form, with today's");
    if (m->repeats != 1) { *m = keep; fake_now = keep_now; return; }
    Task *t = &m->t[m->n - 1]; int id = t->id;
    check(t->repeat == m->repeat[0].id && !t->by_rule && day_key(t->due) == day_key(fake_now), "repeat: today's task");
    snprintf(n, sizeof n, "51-repetir-guardada-%s", sfx); save(c, n, 2); fake_ticks += 6000;
    // no days: it says so
    app_debug_new("x", KIND_TIME, FREE_FILE, 0x02, 0); app_frame(c, &in); click(c, 20, 160); click(c, 60, APP_H - 20);
    check(m->repeats == 1 && shows(c, L("Elige al menos un día.", "Pick at least one day."), CREAM), "repeat: no days"); fake_ticks += 6000;
    // the task says it, and links to the list; one the rule made cannot be deleted as a mistake
    app_debug_screen(1, id); app_frame(c, &in); app_frame(c, &in);
    snprintf(b, sizeof b, L("Se repite: %s.", "Repeats: %s."), L("lun, mar, mié y jue", "Mon, Tue, Wed and Thu"));
    check(shows(c, b, MUTED) && shows(c, L("Borrar tarea", "Delete task"), INK), "repeat: the task says it");
    snprintf(n, sizeof n, "52-repetir-tarea-%s", sfx); save(c, n, 2);
    t->by_rule = true; app_frame(c, &in);
    check(shows(c, L("Rendirme con esta", "Give up on this one"), INK), "repeat: the rule's task is not deleted");
    // Settings and the list
    Repeat r = m->repeat[0]; r.kind = KIND_DELIVER; r.free = FREE_WITNESS; r.due = 18 * 60; r.plan = 16 * 60; r.days = 0x7F;
    str_copy(r.title, L("Práctica de piano con un nombre larguísimo para ver si cabe", "Piano practice with a very long name to see if it fits here"), sizeof r.title); repeat_add(m, &r);
    r = m->repeat[0]; r.block = m->s.blocks ? m->s.block[0].id : 0; r.days = 0x41; str_copy(r.title, L("Repasar apuntes", "Go over notes"), sizeof r.title); repeat_add(m, &r);
    str_copy(r.title, L("Leer", "Read"), sizeof r.title); repeat_add(m, &r);
    app_debug_screen(3, 0); app_frame(c, &in);
    Input wheel = none(); wheel.mx = 100; wheel.my = 200; wheel.wheel = -230; app_frame(c, &wheel); app_frame(c, &in);
    check(shows(c, L("y 1 más", "and 1 more"), MUTED), "repeat: Settings shows three and how many more");
    snprintf(n, sizeof n, "53-repetir-ajustes-%s", sfx); save(c, n, 2);
    wheel.wheel = -700; app_frame(c, &wheel); app_frame(c, &in);
    check(shows(c, L("en una que se repite", "in a repeating task"), MUTED), "repeat: its witness stays");
    snprintf(n, sizeof n, "54-repetir-testigos-%s", sfx); save(c, n, 2);
    app_debug_screen(15, 0); app_frame(c, &in); app_frame(c, &in);
    snprintf(n, sizeof n, "55-repetir-lista-%s", sfx); save(c, n, 2);
    // stopping: two clicks, also while the cat covers, and the task stays
    check(should_block(m, fake_now), "repeat: the cat covers");
    int y = 0; const char *stop = L("Dejar de repetir", "Stop repeating");
    for (int i = 40; i < 200 && !y; i++) { Input h = none(); h.mx = 20; h.my = i; app_frame(c, &h); if (shows(c, stop, ACCENT)) y = i; }
    click(c, 20, y + 4);
    check(m->repeats == 4 && shows(c, L("Toca otra vez para dejar de repetirla", "Tap again to stop repeating it"), CREAM), "repeat: the first click asks");
    snprintf(n, sizeof n, "56-repetir-seguro-%s", sfx); save(c, n, 2);
    click(c, 20, y + 4);
    check(m->repeats == 3 && task_find(m, id) && task_find(m, id)->state == ST_PENDING && !task_find(m, id)->repeat, "repeat: stopped, today's stays");
    snprintf(n, sizeof n, "57-repetir-dejada-%s", sfx); save(c, n, 2); fake_ticks += 6000;
    wheel.wheel = -2000; app_frame(c, &wheel); app_frame(c, &in);
    snprintf(n, sizeof n, "58-repetir-abajo-%s", sfx); save(c, n, 2);
    m->repeats = 0; app_debug_screen(15, 0); app_frame(c, &in); app_frame(c, &in);
    snprintf(n, sizeof n, "59-repetir-ninguna-%s", sfx); save(c, n, 2);
    // midnight in the running app: a file saved in time is done; one that was not gives way to the new one
    for (int saved = 0; saved < 2; saved++) {
        m->n = m->repeats = 0; m->s.last_day = 20270113; fake_now = time_of(2027, 1, 13, 23, 58, 0);
        r = (Repeat){ .kind = KIND_DELIVER, .free = FREE_FILE, .path = "a.txt", .due = 1439, .plan = -1, .days = 0x7F }; repeat_add(m, &r);
        app_tick(); check(m->n == 1 && m->t[0].state == ST_PENDING, "repeat: the app makes today's");
        fake_file = saved ? "a.txt" : 0; fake_mtime = fake_now + 60;
        fake_now += 180; app_tick();                                          // a moment later, before the files' ten seconds
        check(m->n == 2 && m->t[0].state == (saved ? ST_DONE : ST_GAVE_UP) && m->t[1].state == ST_PENDING, "repeat: midnight");
        app_tick(); check(m->n == 2, "repeat: only one a day");
        fake_file = 0; fake_ticks += 6000;
    }
    *m = keep; fake_now = keep_now; app_debug_screen(0, 0);
}

// Text fields and scrolling, on their own.
static int ui_checks(void) {
    int bad = 0;
    Canvas c = canvas_new(APP_W, APP_H);
    char buf[300]; memset(buf, 'a', 150); buf[150] = 0;
    // a long secret: every Backspace changes what you see
    Input in = none(); ui.focus = 7;
    ui_begin(&c, &in); field(7, 12, 50, 200, buf, sizeof buf, "x", true); ui_end();
    Canvas before = canvas_new(APP_W, APP_H); memcpy(before.px, c.px, sizeof(u32) * APP_W * APP_H);
    in.key = KEY_BACK; ui_begin(&c, &in); field(7, 12, 50, 200, buf, sizeof buf, "x", true); bool ed = ui.edited; ui_end();
    in.key = 0; ui_begin(&c, &in); field(7, 12, 50, 200, buf, sizeof buf, "x", true); ui_end();
    if (strlen(buf) != 149 || !ed) { puts("FAIL backspace"); bad++; }
    if (!memcmp(before.px, c.px, sizeof(u32) * APP_W * APP_H)) { puts("FAIL backspace does not show on a long secret"); bad++; }
    canvas_free(&before);
    // the little x empties it in one click, also scrolled
    ui.scroll = 100; in = none(); in.mx = 12 + 200 - 8; in.my = 150 - 100 + 8; in.pressed = true;
    ui_begin(&c, &in); field(7, 12, 150, 200, buf, sizeof buf, "x", true); ed = ui.edited; ui_end();
    if (buf[0] || !ed) { puts("FAIL clear button"); bad++; }
    // the wheel area does not move with the scroll
    in = none(); in.mx = 100; in.my = 350; ui.in = &in;
    if (!over_area(0, 32, APP_W, APP_H - 32)) { puts("FAIL wheel area"); bad++; }
    ui.scroll = 0; ui.focus = ui.focus_next = 0;
    canvas_free(&c);
    return bad;
}

int main(void) {
    mkdir("build", 0755); mkdir("build/shots", 0755);
    if (ui_checks()) return 1;
    setenv("TZ", "America/Mexico_City", 1); tzset();
    fake_now = time_of(2027, 1, 13, 10, 20, 0);
    setenv("NOTMEOW_DEMO", "1", 1);
    app_init();
    Model *m = app_debug_model();
    // a fuller day than the demo
    m->s.day_start = 8 * 60; m->s.day_end = 21 * 60 + 30;
    str_copy(m->s.canvas_url, "experiencia21.tec.mx", URL_MAX); str_copy(m->s.canvas_token, "7~abcdef", 200);
    m->s.witnesses = 1; str_copy(m->s.witness[0].name, "Mamá", 48); str_copy(m->s.witness[0].secret, "JBSWY3DPEHPK3PXP", 40);
    m->t[0].witness = 0;
    Task *t = task_add(m); str_copy(t->title, "Ensayo final · Historia de México", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_CANVAS;
    t->due = time_of(2027, 1, 14, 23, 59, 0); t->canvas_course = 501; t->canvas_assignment = 7001; t->created = fake_now - 86400;
    t = task_add(m); str_copy(t->title, "Proyecto de programación", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_COMMIT;
    t->due = time_of(2027, 1, 20, 23, 59, 0); str_copy(t->path, "C:\\Users\\dani\\code\\proyecto", PATH_MAX_NM); t->created = fake_now - 86400;
    t = task_add(m); str_copy(t->title, "Reporte de laboratorio", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_FILE;
    t->due = time_of(2027, 1, 12, 23, 59, 0); str_copy(t->path, "C:\\Users\\dani\\Documents\\reporte.docx", PATH_MAX_NM); t->created = fake_now - 86400 * 3;
    t = task_add(m); str_copy(t->title, "Quiz 3: derivadas · Cálculo", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_CANVAS;
    t->due = time_of(2027, 1, 11, 23, 59, 0); t->state = ST_DONE; t->how = HOW_CANVAS; t->done_at = fake_now - 3600;
    // some history and some tasks further ahead, for the list by days
    struct { const char *title; int st; i64 done; } past[] = {
        { "Tarea 5: integrales", ST_DONE, time_of(2027, 1, 12, 20, 10, 0) },
        { "Lectura cap. 3 · Física", ST_DONE, time_of(2027, 1, 11, 18, 30, 0) },
        { "Ejercicios de repaso", ST_GAVE_UP, time_of(2027, 1, 10, 22, 0, 0) },
        { "Laboratorio 2 · Química", ST_DONE, time_of(2027, 1, 3, 12, 0, 0) },
    };
    for (int i = 0; i < 4; i++) {
        t = task_add(m); str_copy(t->title, past[i].title, TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_FILE;
        t->state = past[i].st; t->how = past[i].st == ST_DONE ? HOW_BY_HAND : HOW_NONE; t->done_at = past[i].done; t->due = past[i].done + 3600; t->created = t->done_at - 86400 * 2;
    }
    t = task_add(m); str_copy(t->title, "Exposición · Ética", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_FILE;
    t->due = time_of(2027, 1, 16, 9, 0, 0); t->created = fake_now - 86400;
    t = task_add(m); str_copy(t->title, "Examen parcial · Cálculo", TITLE_MAX); t->kind = KIND_DELIVER; t->free = FREE_WITNESS;
    t->due = time_of(2027, 1, 28, 11, 0, 0); t->created = fake_now - 86400;
    // planned: the essay today at 5, the project in a work block on weekdays
    task_find(m, 3)->plan_at = time_of(2027, 1, 13, 17, 0, 0);
    Block *bk = block_add(&m->s); str_copy(bk->name, "Tarde de estudio", sizeof bk->name);
    bk->days = 0x3E; bk->start = 16 * 60; bk->end = 19 * 60; bk->work = 50; bk->rest = 10;
    task_find(m, 4)->block = bk->id;

    Canvas c = canvas_new(APP_W, APP_H);
    Input in = none();
    for (int l = 2; l >= 1; l--) {
        lang = l;
        const char *sfx = l == 2 ? "es" : "en";
        struct { int screen, task; const char *name; } list[] = {
            { 0, 0, "1-hoy" }, { 1, 1, "2-testigo" }, { 1, 2, "3-timer" }, { 1, 3, "4-canvas" }, { 1, 4, "5-commit" }, { 1, 6, "6-listo" },
            { 2, 0, "7-nueva" }, { 3, 0, "8-ajustes" }, { 4, 0, "9-apps" }, { 7, 0, "10-emergencia" }, { 8, 0, "11-luna" },
        };
        for (size_t i = 0; i < sizeof list / sizeof *list; i++) {
            app_debug_screen(list[i].screen, list[i].task);
            app_frame(&c, &in); app_frame(&c, &in);
            char n[64]; snprintf(n, sizeof n, "%s-%s", list[i].name, sfx);
            save(&c, n, 2);
        }
        app_debug_witness("Mamá"); app_frame(&c, &in);
        char n[64]; snprintf(n, sizeof n, "12-qr-%s", sfx); save(&c, n, 2);
        // settings scrolled down
        str_copy(m->s.ical_url, "https://calendar.google.com/calendar/ical/ejemplo%40gmail.com/private-0123456789abcdef0123456789abcdef/basic.ics", URL_MAX);
        app_debug_screen(3, 0);
        Input wheel = none(); wheel.mx = 100; wheel.my = 200; wheel.wheel = -360;
        app_frame(&c, &wheel); app_frame(&c, &in);
        snprintf(n, sizeof n, "13-ajustes-abajo-%s", sfx); save(&c, n, 2);
        // the note and the cat on a covered window
        Canvas card = canvas_new(CARD_W, CARD_H); app_card(&card);
        snprintf(n, sizeof n, "14-nota-%s", sfx); save(&card, n, 3);
        canvas_free(&card);
        // the Konami code from the home screen opens Luna
        app_debug_screen(0, 0);
        int keys[] = { KEY_UP, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_LEFT, KEY_RIGHT, 'b', 'a' };
        for (int k = 0; k < 10; k++) {
            Input key = none();
            if (keys[k] < 32) key.key = keys[k]; else key.text[0] = (char)keys[k];
            app_frame(&c, &key);
        }
        app_frame(&c, &in);
        snprintf(n, sizeof n, "16-konami-%s", sfx); save(&c, n, 2);
        app_debug_screen(3, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "17-ajustes-con-luna-%s", sfx); save(&c, n, 2);
        // the first-run guide
        for (int w = 0; w < 5; w++) {
            app_debug_welcome(w); app_frame(&c, &in); app_frame(&c, &in);
            snprintf(n, sizeof n, "18-guia-%d-%s", w + 1, sfx); save(&c, n, 2);
        }
        // planning a task, and the work blocks
        app_debug_screen(10, 3); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "19-planear-%s", sfx); save(&c, n, 2);
        app_debug_screen(10, 4); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "19-planear-bloque-%s", sfx); save(&c, n, 2);
        app_debug_block(1); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "20-bloque-%s", sfx); save(&c, n, 2);
        i64 keep = fake_now;
        fake_now = time_of(2027, 1, 13, 16, 10, 0);
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "21-turno-%s", sfx); save(&c, n, 2);
        fake_now = time_of(2027, 1, 13, 16, 55, 0);
        Task *ens = task_find(m, 1); int st = ens->state; ens->state = ST_DONE;      // so only the block is left to cover
        Task *rep = task_find(m, 5); int st5 = rep->state; rep->state = ST_DONE;
        Task *lee = task_find(m, 2); int st2 = lee->state; lee->state = ST_DONE;
        Task *can = task_find(m, 3); int st3 = can->state; can->state = ST_DONE;
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "22-descanso-%s", sfx); save(&c, n, 2);
        ens->state = st; rep->state = st5; lee->state = st2; can->state = st3;
        fake_now = keep;
        // the list by days, its filters, and a wider look
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "23-por-dias-%s", sfx); save(&c, n, 2);
        Input open = none(); open.mx = APP_W - 20; open.my = 92; open.pressed = true; open.down = true;
        app_frame(&c, &open); app_frame(&c, &in);
        snprintf(n, sizeof n, "24-filtros-%s", sfx); save(&c, n, 2);
        Input shut = none(); shut.mx = 150; shut.my = 380; shut.pressed = true;   // a click outside closes them
        app_frame(&c, &shut); app_frame(&c, &in);
        m->s.view_ahead = VIEW_ALL; m->s.view_back = 30;
        app_frame(&c, &in);
        snprintf(n, sizeof n, "25-todo-%s", sfx); save(&c, n, 2);
        Input down = none(); down.mx = 150; down.my = 250; down.wheel = -400;
        app_frame(&c, &down); app_frame(&c, &in);
        snprintf(n, sizeof n, "26-todo-abajo-%s", sfx); save(&c, n, 2);
        m->s.view_hide_done = true; m->s.view_ahead = 0;
        Input up = none(); up.mx = 150; up.my = 250; up.wheel = 4000;
        app_frame(&c, &up); app_frame(&c, &in);
        snprintf(n, sizeof n, "27-solo-hoy-%s", sfx); save(&c, n, 2);
        m->s.view_hide_done = false; m->s.view_ahead = 7; m->s.view_back = 1;
        // a new version: on the home screen, while the cat is lying down, downloading, and in settings
        i64 keep2 = fake_now;
        fake_now = time_of(2027, 1, 13, 10, 20, 0);
        Task *rep2 = task_find(m, 5); int was = rep2->state;
        app_debug_update("0.3.1", 2, false);
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "28-version-nueva-%s", sfx); save(&c, n, 2);
        for (int z = 0; z < m->n; z++) if (m->t[z].state == ST_PENDING && m->t[z].due < fake_now) m->t[z].state = ST_DONE;
        int ks[TASKS_MAX]; for (int z = 0; z < m->n; z++) { ks[z] = m->t[z].state; if (m->t[z].state == ST_PENDING) m->t[z].state = ST_DONE; }
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "29-version-libre-%s", sfx); save(&c, n, 2);
        app_debug_update("0.3.1", 3, true);
        app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "30-descargando-%s", sfx); save(&c, n, 2);
        for (int z = 0; z < m->n; z++) m->t[z].state = ks[z];
        rep2->state = was;
        app_debug_update("0.3.1", 2, false);
        app_debug_screen(3, 0);
        Input wheel2 = none(); wheel2.mx = 100; wheel2.my = 200; wheel2.wheel = -2000;
        app_frame(&c, &in); app_frame(&c, &wheel2); app_frame(&c, &wheel2); app_frame(&c, &in);
        snprintf(n, sizeof n, "31-ajustes-versiones-%s", sfx); save(&c, n, 2);
        app_debug_update("", 0, false);
        app_debug_screen(3, 0); app_frame(&c, &wheel2); app_frame(&c, &in);
        snprintf(n, sizeof n, "32-ajustes-al-dia-%s", sfx); save(&c, n, 2);
        fake_now = keep2;
        // croquetas and the shop
        int keep_who = m->s.who; Settings keep_s = m->s;
        m->s.coins = 245; m->s.coins_day = day_key(fake_now); m->s.coins_today = 30; m->s.best_streak = 9;
        m->s.owned = (1u << ACC_MONO) | (1u << ACC_LENTES) | (1u << ACC_COPA) | (1u << (IT_BED0 + BED_CAJA));
        m->s.wear = ACC_COPA + 1; m->s.bed = BED_CAJA + 1;
        app_debug_screen(12, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "33-tienda-%s", sfx); save(&c, n, 2);
        check(shows(&c, L("Ya es tuyo", "Already yours"), MUTED), "shop: something you own");
        check(shows(&c, L("Lo trae puesto", "Wearing it"), MUTED), "shop: what it is wearing");
        check(shows(&c, "50 croquetas", MUTED), "shop: a price");
        Input sdown = none(); sdown.mx = 150; sdown.my = 300; sdown.wheel = -1000;
        app_frame(&c, &sdown); app_frame(&c, &sdown); app_frame(&c, &in);
        snprintf(n, sizeof n, "34-tienda-abajo-%s", sfx); save(&c, n, 2);
        check(shows(&c, L("Ganado con una racha de 7 días", "Earned with a 7-day streak"), MUTED), "shop: a streak you reached");
        check(shows(&c, L("Con una racha de 100 días (tu mejor: 9)", "With a 100-day streak (your best: 9)"), MUTED), "shop: a streak still to reach");
        check(shows(&c, L("Ahí duerme", "Sleeps on it"), MUTED), "shop: the bed in use");
        check(shows(&c, "260 croquetas", MUTED), "shop: a bed's price");
        app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "35-inicio-croquetas-%s", sfx); save(&c, n, 2);
        m->s.who = WHO_PANPAN; m->s.wear = ACC_MEDALLA + 1; m->s.bed = 0;
        app_debug_screen(12, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "36-tienda-panpan-%s", sfx); save(&c, n, 2);
        m->s.who = WHO_LUNA; m->s.luna = true; m->s.owned |= (1u << ACC_SOL) | (1u << (IT_BED0 + BED_COBIJA)); m->s.wear = ACC_SOL + 1; m->s.bed = BED_COBIJA + 1;
        app_debug_screen(12, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "36b-tienda-luna-%s", sfx); save(&c, n, 2);
        app_frame(&c, &sdown); app_frame(&c, &in);
        check(shows(&c, L("Luna no lo usa: ya trae su paliacate", "Luna skips it: she has her bandana"), MUTED), "shop: what Luna does not use");
        // Biscuit buys the bow: the message has his name
        m->s.who = WHO_BISCUIT; m->s.owned = 0; m->s.wear = m->s.bed = 0; m->s.coins = 300;
        app_debug_screen(12, 0); app_frame(&c, &in); click(&c, APP_W - 30, 139);
        check(m->s.wear == ACC_MONO + 1, "shop: Biscuit buys the bow");
        check(shows(&c, L("Biscuit ya lo trae puesto.", "Biscuit is wearing it now."), CREAM), "shop: the message names Biscuit");
        snprintf(n, sizeof n, "36c-tienda-biscuit-%s", sfx); save(&c, n, 2);
        fake_ticks += 6000;                                       // the message goes away
        // friends: before joining, and in a group
        app_debug_friends(false);
        str_copy(m->s.my_name, "Dani", sizeof m->s.my_name);
        app_debug_screen(13, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "38-amigos-sin-grupo-%s", sfx); save(&c, n, 2);
        app_debug_friends(true); m->s.wear = ACC_LENTES + 1;
        app_debug_screen(13, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "39-amigos-%s", sfx); save(&c, n, 2);
        check(shows(&c, L("El martes se reparte.", "It is shared out on Tuesday."), MUTED), "friends: shared out on Tuesday");
        Input fdown = none(); fdown.mx = 150; fdown.my = 300; fdown.wheel = -1000;
        app_frame(&c, &fdown); app_frame(&c, &fdown); app_frame(&c, &in);
        snprintf(n, sizeof n, "40-amigos-abajo-%s", sfx); save(&c, n, 2);
        m->s.bet_week[0] = 0;
        app_debug_screen(13, 0); app_frame(&c, &in); app_frame(&c, &in);
        snprintf(n, sizeof n, "41-amigos-apostar-%s", sfx); save(&c, n, 2);
        app_debug_friends(false); m->s.token[0] = 0; m->s.my_name[0] = 0;
        m->s = keep_s; m->s.who = keep_who;
        // from the calendar: one event is already a task
        FILE *cf = fopen("tests/fixtures/calendar.ics", "rb");
        if (cf) {
            static char ics[8192]; size_t len = fread(ics, 1, sizeof ics - 1, cf); ics[len] = 0; fclose(cf);
            i64 keep3 = fake_now; fake_now = time_of(2027, 1, 4, 7, 0, 0);
            str_copy(m->s.ical_url, "https://calendar.google.com/calendar/ical/x/basic.ics", sizeof m->s.ical_url);
            Task *ct = task_add(m); str_copy(ct->title, "Entrega: proyecto, parte 1", sizeof ct->title);
            ct->kind = KIND_DELIVER; ct->free = FREE_FILE; ct->due = time_of(2027, 1, 8, 23, 59, 0); ct->created = fake_now;
            snprintf(ct->source, sizeof ct->source, "ical:entrega-1@google.com@%d", day_key(time_of(2027, 1, 8, 0, 0, 0)));
            app_debug_calendar(ics, fake_now); app_frame(&c, &in); app_frame(&c, &in);
            snprintf(n, sizeof n, "42-calendario-%s", sfx); save(&c, n, 2);
            task_remove(m, ct->id); m->s.ical_url[0] = 0; fake_now = keep3;
        }
        give_up_checks(&c, m, sfx);
        notice_checks(&c, m, sfx);
        week_checks(&c, m, sfx);
        repeat_checks(&c, m, sfx);
        // the home list with nothing to show: every kind of empty, with and without the filters open
        {
            static Model keepM; keepM = *m;
            i64 keep4 = fake_now; fake_now = time_of(2027, 1, 13, 10, 20, 0);
            struct { const char *name; int tasks, ahead, back; bool hide; } em[] = {
                { "sin-tareas", 0, 7, 1, false },              // no tasks at all
                { "solo-hechas-viejas", 1, 7, 1, false },      // only things done long ago
                { "solo-mas-adelante", 2, 7, 1, false },       // only things far ahead
                { "hoy-nada", 2, 0, 0, false },                // "Today" with things next week
                { "sin-hechas", 1, 7, VIEW_ALL, true },        // done ones hidden, nothing pending
            };
            for (int e = 0; e < (int)(sizeof em / sizeof *em); e++) {
                m->n = 0; m->s.view_ahead = em[e].ahead; m->s.view_back = em[e].back; m->s.view_hide_done = em[e].hide;
                for (int q = 0; em[e].tasks == 1 && q < 3; q++) {
                    Task *et = task_add(m); snprintf(et->title, sizeof et->title, "Tarea vieja %d", q + 1);
                    et->kind = KIND_DELIVER; et->free = FREE_FILE; et->created = fake_now - 20 * 86400;
                    et->due = fake_now - (10 + q) * 86400; et->state = ST_DONE; et->how = HOW_BY_HAND; et->done_at = et->due;
                }
                for (int q = 0; em[e].tasks == 2 && q < 2; q++) {
                    Task *et = task_add(m); snprintf(et->title, sizeof et->title, "Ensayo %d", q + 1);
                    et->kind = KIND_DELIVER; et->free = FREE_FILE; et->created = fake_now; et->due = fake_now + (12 + q) * 86400;
                }
                app_debug_screen(0, 0); app_frame(&c, &in); app_frame(&c, &in);
                snprintf(n, sizeof n, "43-vacio-%d-%s-%s", e + 1, em[e].name, sfx); save(&c, n, 2);
            }
            *m = keepM; fake_now = keep4;
        }
    }
    {   // the cat on a covered window with a bed and glasses
        Settings keep_s = m->s;
        m->s.owned = (1u << IT_N) - 1; m->s.best_streak = 100;
        int wears[] = { ACC_LENTES, ACC_GORRITO, ACC_BUFANDA, ACC_MAGO, ACC_SOL }, bedsel[] = { BED_CAJA, BED_COJIN, BED_CANASTA, BED_COBIJA, BED_COBIJA };
        int whos2[] = { WHO_MISIFUS, WHO_TRIKI, WHO_PANPAN, WHO_HIGGS, WHO_LUNA };
        Canvas cat = canvas_new(CAT_W * 4, CAT_H * 5);
        for (int r = 0; r < 5; r++) {
            m->s.wear = wears[r] + 1; m->s.bed = bedsel[r] + 1; m->s.who = whos2[r];
            int anims[] = { AN_LLEGAR, AN_ECHADO, AN_MOLESTO, AN_DORMIDO };
            for (int a = 0; a < 4; a++) {
                Cat k = { 0 }; k.anim = anims[a]; k.frame = 1;
                Canvas one = canvas_new(CAT_W, CAT_H); cat_draw(&one, &k);
                for (int y = 0; y < CAT_H; y++) for (int x = 0; x < CAT_W; x++) cat.px[(r * CAT_H + y) * cat.w + a * CAT_W + x] = one.px[y * CAT_W + x];
                canvas_free(&one);
            }
        }
        save(&cat, "37-ventana-con-cama", 3);
        canvas_free(&cat);
        m->s = keep_s;
    }
    int whos[] = { WHO_MISIFUS, WHO_TRIKI, WHO_DAMI, WHO_HIGGS, WHO_MOLLY, WHO_FELIX, WHO_PULGA, WHO_PANPAN, WHO_BISCUIT };
    for (int wi = 0; wi < (int)(sizeof whos / sizeof *whos); wi++) {
        int who = whos[wi];
        m->s.who = who;
        Canvas cat = canvas_new(CAT_W * 4, CAT_H);
        int anims[] = { AN_LLEGAR, AN_ECHADO, AN_MOLESTO, AN_DORMIDO };
        for (int a = 0; a < 4; a++) {
            Cat k = { 0 }; k.anim = anims[a]; k.frame = 1;
            Canvas one = canvas_new(CAT_W, CAT_H); cat_draw(&one, &k);
            for (int y = 0; y < CAT_H; y++) for (int x = 0; x < CAT_W; x++) cat.px[y * cat.w + a * CAT_W + x] = one.px[y * CAT_W + x];
            for (int x = 0; x < CAT_W; x++) if (!(cat.px[CAT_EDGE * cat.w + a * CAT_W + x] >> 24)) cat.px[CAT_EDGE * cat.w + a * CAT_W + x] = 0xFF3366CC;
            canvas_free(&one);
        }
        char n[64]; snprintf(n, sizeof n, "15-gato-%d", who); save(&cat, n, 3);
        canvas_free(&cat);
    }
    canvas_free(&c);
    if (bad) return 1;
    puts("ok");
    return 0;
}
