// The line between the shared code and each operating system. src/win and
// src/mac provide the plat_ functions; app.c provides the app_ ones.
#pragma once
#include "nm.h"
#include "gfx.h"

// ---- provided by the platform ------------------------------------------------
uint32_t plat_ticks(void);                 // milliseconds; only differences matter
i64 plat_now(void);                        // unix seconds
const char *plat_data_dir(void);           // where notmeow.txt lives (UTF-8, made if missing)
char *plat_read_file(const char *path, size_t *len);           // malloc'd, 0-terminated; null if it fails
bool plat_write_file(const char *path, const char *data, size_t len);   // replaces it whole
bool plat_stat(const char *path, bool *is_dir, i64 *mtime, i64 *size);
void plat_random(uint8_t *out, int n);
// Asks for a URL in the background. bearer may be null. Returns an id, 0 if it could not start.
int plat_http_get(const char *url, const char *bearer);
typedef struct { int status; char *body; size_t len; } HttpResp;   // status 0: no answer. body malloc'd or null, 0-terminated
// The same for a file (a new version): any kind of content, followed to where it really is.
int plat_http_download(const char *url);
// Sends JSON (POST, PUT or DELETE) and takes the answer like plat_http_get. body may be null.
int plat_http_send(const char *method, const char *url, const char *bearer, const char *body);
bool plat_http_take(int id, HttpResp *r);                      // true once it finished
void plat_open_url(const char *url);
// The computer's default web browser, as one word: chrome, edge, brave, firefox, opera,
// vivaldi, arc, safari, or "" when it can't tell. Only to open the right instructions.
const char *plat_browser(void);
void plat_choose_path(int purpose, bool folder);               // later calls app_chosen(purpose, path)
char *plat_clipboard(void);                                    // malloc'd or null
int plat_running_apps(AppRef *out, int cap);                   // apps with a window open now
bool plat_app_from_path(const char *path, AppRef *out);        // a chosen .exe or .app
void plat_autostart(bool on);
int plat_ui_lang(void);                    // 1 English, 2 Spanish
void plat_show_main(void);
void plat_hide_main(void);                 // the window's own close button: hide it, the cat keeps working
void plat_minimize_main(void);
void plat_quit(void);
void plat_sleep(int ms);
const char *plat_self_id(void);
// A system notification that keeps out of the way: no focus taken, quiet when the computer is
// in do not disturb, dropped if it cannot be shown now. A click on it opens the main window.
void plat_notify(const char *title, const char *text);
// Tells the browsers where the extension's helper is (this same program). Quiet if it cannot.
void plat_bridge_register(void);
// New versions. Can this copy of the app be replaced where it is (a folder it may write to,
// not a Mac app still running from the Downloads quarantine)?
bool plat_update_place_ok(void);
// Puts the downloaded file (NotMeow.exe, or the zip with the Mac app) in place of this one,
// starts it and quits. False if it could not, and then nothing changed.
bool plat_install_update(const char *data, size_t len);
bool plat_main_visible(void);            // our own app id, so nobody blocks Not Meow itself

// ---- provided by app.c -------------------------------------------------------
#define APP_W 300
#define WIN_BUTTONS_W 46          // minimize and close, drawn by the app in the top right corner
#define APP_H 400
enum { KEY_NONE, KEY_BACK, KEY_ENTER, KEY_TAB, KEY_ESC, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
typedef struct {
    int mx, my;                // art pixels, inside the main window
    bool down, pressed;        // button held / went down this frame
    int wheel;                 // pixels of the art to scroll, + up
    int key;                   // KEY_*
    char text[1024];           // typed or pasted text, UTF-8
} Input;

void app_init(void);
void app_tick(void);                       // call about ten times a second
bool app_frame(Canvas *c, const Input *in);   // draws the main window; true while animating
void app_chosen(int purpose, const char *path);
bool app_wants_quit(void);                 // "Quit" from the tray: false means we showed the emergency exit
void app_save_now(void);

// What the overlays need.
bool app_blocking(void);
bool app_blocks(const char *app_id);
#define CARD_W 236
#define CARD_H 112
void app_card(Canvas *c);                  // the note in the middle of a covered window
void app_poked(void);                      // someone clicked a covered window

// The cat on one covered window. Each overlay keeps its own.
#define CAT_W 60
#define CAT_H 76
#define CAT_EDGE 58                        // the row that sits on the window's top edge
typedef struct { int anim, frame; uint32_t next, since, poked; bool leaving, gone, started; } Cat;
void cat_start(Cat *k, uint32_t now);
void cat_poke(Cat *k, uint32_t now);
void cat_leave(Cat *k, uint32_t now);
bool cat_step(Cat *k, uint32_t now);       // true when the picture changed
void cat_draw(Canvas *c, const Cat *k);    // into a CAT_W x CAT_H canvas
int app_who(void);
bool app_hand_cursor(void);
bool app_drag_ok(int x, int y);           // a press here moves the window (the empty top band)
int app_selftest(const char *canvas_base_url);   // writes selftest.txt next to the save; returns failures
// Asks a pretend GitHub for a new version and puts it in place of this program (for the CI).
int app_update_selftest(const char *base_url);  // writes update-selftest.txt; returns failures
void app_updated(void);
int app_groups_selftest(const char *base_url);  // the groups against server/dev.mjs; writes groups-selftest.txt                    // the old version just started us: say so (and leave updated.txt)
