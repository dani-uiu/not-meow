// Not Meow: everything both platforms share. The model, the checks that free
// you, talking to Canvas and the calendar, the cat on covered windows, and the
// screens of the main window.
#include "plat.h"
#include "ui.h"
#include "sprites.h"
#include "canvas.h"
#include "ical.h"
#include "checks.h"
#include "json.h"
#include "totp.h"
#include "bridge.h"
#include "update.h"
#include "shop.h"
#include "groups.h"
#include "repeat.h"
#include "history.h"
#include "notice.h"
#include "vendor/qrcodegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Model M;
static bool dirty; static uint32_t dirty_at;
static void changed(void) { if (!dirty) dirty_at = plat_ticks(); dirty = true; }

static bool es(void) { int l = M.s.lang ? M.s.lang : plat_ui_lang(); return l == 2; }
static const char *T(const char *spanish, const char *english) { return es() ? spanish : english; }
static bool extension_seen(i64 now);

// ---- saving -------------------------------------------------------------------
static char save_path[700];
void app_save_now(void) {
    char *txt = model_write(&M);
    if (txt && plat_write_file(save_path, txt, strlen(txt))) dirty = false;
    free(txt);
}

// ---- time words -----------------------------------------------------------------
static int days_apart(i64 from, i64 to) {      // whole local days, rounding across DST
    i64 x = day_start_of(to) - day_start_of(from);
    return (int)((x >= 0 ? x + 43200 : x - 43200) / 86400);
}
static void fmt_clock(int mins, char *out) { sprintf(out, "%d:%02d", mins / 60 % 24, mins % 60); }
static void fmt_when(i64 t, i64 now, char *out, int cap) {
    static const char *dES[] = { "dom", "lun", "mar", "mié", "jue", "vie", "sáb" }, *dEN[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *mES[] = { "ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic" };
    static const char *mEN[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    When w = when_of(t); char clock[8]; fmt_clock(w.h * 60 + w.mi, clock);
    int dd = days_apart(now, t);
    if (dd == 0) snprintf(out, (size_t)cap, "%s %s", T("hoy", "today"), clock);
    else if (dd == 1) snprintf(out, (size_t)cap, "%s %s", T("mañana", "tomorrow"), clock);
    else if (dd == -1) snprintf(out, (size_t)cap, "%s %s", T("ayer", "yesterday"), clock);
    else if (es()) snprintf(out, (size_t)cap, "%s %d %s %s", dES[w.wday], w.d, mES[w.mo - 1], clock);
    else snprintf(out, (size_t)cap, "%s %s %d %s", dEN[w.wday], mEN[w.mo - 1], w.d, clock);
}
static void fmt_day(i64 t, i64 now, char *out, int cap) {
    char b[48]; fmt_when(t, now, b, sizeof b);
    char *sp = strrchr(b, ' '); if (sp) *sp = 0;
    str_copy(out, b, (size_t)cap);
}

// ---- the network ------------------------------------------------------------------
enum { JOB_NONE, JOB_SELF, JOB_PLANNER, JOB_SUB, JOB_LOOKUP, JOB_ICAL };
typedef struct { int type, task; } Job;
static Job queue[32]; static int nq;
static Job job; static int job_http;
static char canvas_base_url[URL_MAX];
static char canvas_msg[200]; static bool canvas_ok;
static char ical_msg[200]; static CalEvent cal[80]; static int ncal = -1; static uint32_t cal_at;
static uint32_t last_planner, last_sub_round, last_local;
typedef struct { int id, cv; i64 at; } Seen;
static Seen seen[64];

static void remember(int id, int cv) {
    int slot = 0;
    for (int i = 0; i < 64; i++) { if (seen[i].id == id) { slot = i; break; } if (seen[i].at < seen[slot].at) slot = i; }
    seen[slot] = (Seen){ id, cv, plat_now() };
}
static Seen *seen_of(int id) { for (int i = 0; i < 64; i++) if (seen[i].id == id && seen[i].at) return &seen[i]; return 0; }
static bool canvas_ready(void) { return M.s.canvas_token[0] && canvas_base(M.s.canvas_url, canvas_base_url, sizeof canvas_base_url); }
static void enqueue(int type, int task) {
    if (job.type == type && job.task == task) return;
    for (int i = 0; i < nq; i++) if (queue[i].type == type && queue[i].task == task) return;
    if (nq < 32) queue[nq++] = (Job){ type, task };
}
static const char *cv_words(int cv) {
    switch (cv) {
    case CV_DONE: return T("Canvas dice que ya está entregada.", "Canvas says it is handed in.");
    case CV_NOT_YET: return T("Canvas todavía no la ve entregada.", "Canvas does not show it handed in yet.");
    case CV_BAD_TOKEN: return T("Canvas no aceptó el token. Revisa que esté completo o crea otro.", "Canvas did not accept the token. Check it is complete or make a new one.");
    case CV_NOT_FOUND: return T("Esa tarea no existe para tu cuenta. Revisa el enlace.", "That assignment does not exist for your account. Check the link.");
    case CV_NO_NET: return T("No hubo respuesta. ¿Hay internet?", "No answer. Is the internet on?");
    case CV_NOT_CANVAS: return T("Esa dirección no respondió como Canvas. Revísala.", "That address did not answer like Canvas. Check it.");
    case CV_SERVER: return T("Canvas tuvo un problema. Vuelvo a intentar en un rato.", "Canvas had a problem. Trying again in a while.");
    default: return T("Canvas respondió algo raro. Vuelvo a intentar en un rato.", "Canvas answered something odd. Trying again in a while.");
    }
}
static void start_job(void) {
    if (job.type || !nq) return;
    job = queue[0]; memmove(queue, queue + 1, sizeof(Job) * (size_t)--nq);
    char url[900];
    if (job.type == JOB_ICAL) {
        str_copy(url, M.s.ical_url, sizeof url);
        if (!strncmp(url, "webcal://", 9)) { memmove(url + 8, url + 9, strlen(url + 9) + 1); memcpy(url, "https://", 8); }
        job_http = plat_http_get(url, 0);
    } else {
        if (!canvas_ready()) { job.type = JOB_NONE; return; }
        Task *t = task_find(&M, job.task);
        if (job.type == JOB_SELF) canvas_url_self(canvas_base_url, url, sizeof url);
        else if (job.type == JOB_PLANNER) canvas_url_planner(canvas_base_url, plat_now(), url, sizeof url);
        else if (job.type == JOB_SUB && t && t->canvas_assignment) canvas_url_submission(canvas_base_url, t->canvas_course, t->canvas_assignment, url, sizeof url);
        else if (job.type == JOB_LOOKUP && t) {
            i64 c, item; int kind = canvas_parse_link(t->path, &c, &item);
            canvas_url_lookup(canvas_base_url, kind, c, item, url, sizeof url);
        } else { job.type = JOB_NONE; return; }
        job_http = plat_http_get(url, M.s.canvas_token);
    }
    if (!job_http) { job.type = JOB_NONE; }
}
static void finish_job(HttpResp *r) {
    i64 now = plat_now();
    Task *t = task_find(&M, job.task);
    int cv;
    switch (job.type) {
    case JOB_SELF: {
        char name[80] = "";
        cv = canvas_read_self(r->status, r->body, name, sizeof name);
        canvas_ok = cv == CV_DONE;
        if (canvas_ok) { snprintf(canvas_msg, sizeof canvas_msg, T("Conectado como %s.", "Connected as %s."), name); enqueue(JOB_PLANNER, 0); }
        else str_copy(canvas_msg, cv_words(cv), sizeof canvas_msg);
        break;
    }
    case JOB_PLANNER: {
        int n = 0;
        cv = canvas_read_planner(&M, r->status, r->body, now, &n);
        if (n) changed();
        if (cv != CV_DONE) { canvas_ok = false; str_copy(canvas_msg, cv_words(cv), sizeof canvas_msg); }
        else canvas_ok = true;
        break;
    }
    case JOB_SUB:
        cv = canvas_read_submission(r->status, r->body);
        if (t) {
            remember(t->id, cv);
            if (cv == CV_DONE) { task_finish(&M, t, HOW_CANVAS, now); changed(); }
        }
        if (cv == CV_BAD_TOKEN) { canvas_ok = false; str_copy(canvas_msg, cv_words(cv), sizeof canvas_msg); }
        break;
    case JOB_LOOKUP: {
        i64 a = 0;
        cv = canvas_read_lookup(r->status, r->body, &a);
        if (t) {
            if (cv == CV_DONE && a) { t->canvas_assignment = a; t->path[0] = 0; changed(); enqueue(JOB_SUB, t->id); }
            else remember(t->id, cv == CV_DONE ? CV_NOT_FOUND : cv);
        }
        break;
    }
    case JOB_ICAL: {
        int n = r->status == 200 ? ical_events(r->body, now, now + 14 * 86400, cal, 80) : -1;
        if (r->status == 0) str_copy(ical_msg, T("No hubo respuesta. ¿Hay internet?", "No answer. Is the internet on?"), sizeof ical_msg);
        else if (n < 0) str_copy(ical_msg, T("Ese enlace no es un calendario. Usa la dirección secreta en formato iCal.", "That link is not a calendar. Use the secret address in iCal format."), sizeof ical_msg);
        else snprintf(ical_msg, sizeof ical_msg, T("Funciona: %d eventos en las próximas dos semanas.", "It works: %d events in the next two weeks."), n);
        ncal = n < 0 ? -1 : n; cal_at = plat_ticks();
        break;
    }
    }
    free(r->body);
    job.type = JOB_NONE; job_http = 0;
}

// ---- new versions ------------------------------------------------------------------------
// GitHub is asked a little after the app opens and then once a day. A newer version is
// downloaded, checked against the fingerprint GitHub gives for the file, and put in place
// once the cat is not lying down and the window is closed, or right away when you press
// Update. With "only tell me" it waits for that press.
static void say(const char *s);
enum { UPS_IDLE, UPS_ASKING, UPS_NEWER, UPS_GETTING, UPS_READY, UPS_FAILED };
static int ups, ups_http; static UpdateInfo upi;
static char *up_data; static size_t up_len;
static bool up_now;                 // you pressed Update: put it in as soon as it is here
static bool up_asked;               // this run already asked
static bool up_tell;                // you pressed "check now": say what GitHub answered
static uint32_t up_retry, boot_ms;  // after no answer, wait until then
static char up_files[300] = UPDATE_FILES;

static bool up_can_install(void) { return update_installable(&upi) && plat_update_place_ok(); }
static void up_check(void) { ups_http = plat_http_get(UPDATE_API, 0); ups = ups_http ? UPS_ASKING : UPS_IDLE; up_asked = true; }
static void up_get(void) { ups_http = plat_http_download(upi.file); ups = ups_http ? UPS_GETTING : UPS_FAILED; }
static void up_install(void) {
    app_save_now();
    if (plat_install_update(up_data, up_len)) { plat_quit(); return; }
    free(up_data); up_data = 0; up_len = 0; up_now = false;
    ups = UPS_FAILED;
}
// The Update button: install it now, or open the release page when the app cannot do it itself.
static void up_press(void) {
    if (ups == UPS_FAILED || !up_can_install()) { plat_open_url(upi.page); return; }
    up_now = true;
    if (ups == UPS_NEWER) up_get();
}
static void update_tick(uint32_t ms, i64 now) {
    HttpResp r;
    switch (ups) {
    case UPS_IDLE: {
        bool due = !up_asked ? ms - boot_ms > 15000 : now - M.s.update_checked >= UPDATE_EVERY;
        if (up_retry && (int32_t)(ms - up_retry) < 0) due = false;
        if (due || up_tell) up_check();
        break;
    }
    case UPS_ASKING: {
        if (!plat_http_take(ups_http, &r)) break;
        int k = update_read(r.status, r.body, UPDATE_ASSET, NM_VERSION, up_files, &upi);
        free(r.body);
        if (k == UPD_NO_NET || k == UPD_ODD) {
            ups = UPS_IDLE; up_retry = ms + 3600000;
            if (up_tell) say(k == UPD_NO_NET ? T("GitHub no respondió. ¿Hay internet?", "GitHub did not answer. Is the internet on?") : T("GitHub respondió algo raro. Se vuelve a intentar en una hora.", "GitHub answered something odd. Trying again in an hour."));
            up_tell = false;
            break;
        }
        up_retry = 0; M.s.update_checked = now; changed();
        if (k == UPD_SAME) { ups = UPS_IDLE; if (up_tell) say(T("Ya tienes la versión más nueva.", "You already have the newest version.")); up_tell = false; break; }
        up_tell = false;
        ups = UPS_NEWER;
        if (!M.s.update_ask && up_can_install()) up_get();
        break;
    }
    case UPS_GETTING:
        if (!plat_http_take(ups_http, &r)) break;
        if (r.status == 200 && update_matches(&upi, r.body, r.len)) { up_data = r.body; up_len = r.len; ups = UPS_READY; }
        else { free(r.body); ups = UPS_FAILED; up_now = false; }
        break;
    case UPS_READY:
        if (should_block(&M, now)) break;
        if (up_now || (!M.s.update_ask && !plat_main_visible())) up_install();
        break;
    case UPS_FAILED:
        if (now - M.s.update_checked >= UPDATE_EVERY) ups = UPS_IDLE;     // try again tomorrow
        break;
    }
}

// ---- groups of friends -----------------------------------------------------------------
// One question to the groups server at a time. It is asked only when something
// happens: the Friends screen opens, focus time grows, you bet or a week ends.
static int my_acc(void);
enum { GJ_NONE, GJ_REGISTER, GJ_CREATE, GJ_JOIN, GJ_VIEW, GJ_HOURS, GJ_PROFILE, GJ_BET, GJ_CLAIM, GJ_LEAVE };
static int gq[12], ngq, gjob, ghttp;
static char gbase[300];
static GroupView gv; static bool gv_ok; static bool g_busy_view;
static char g_msg[200]; static bool g_msg_bad;
static char g_new_group[32], g_code_in[8];
static int g_goal_h = 5, g_bet = 20;
static char g_last_profile[200];
static uint32_t g_hours_at, g_claim_at, g_profile_at;
static char g_week[10]; static int g_minutes;       // what the question on its way is about
static void g_enqueue(int j) {
    if (gjob == j) return;
    for (int i = 0; i < ngq; i++) if (gq[i] == j) return;
    if (ngq < 12) gq[ngq++] = j;
}
static void g_say(const char *s, bool bad) { str_copy(g_msg, s, sizeof g_msg); g_msg_bad = bad; }
static void g_start(i64 now) {
    if (gjob || !ngq) return;
    gjob = gq[0]; memmove(gq, gq + 1, sizeof(int) * (size_t)--ngq);
    char url[500], body[400]; char wk[10]; iso_week(now, wk);
    str_copy(g_week, wk, sizeof g_week);
    const char *tok = M.s.token[0] ? M.s.token : 0;
    if (gjob != GJ_REGISTER && !tok) { gjob = GJ_NONE; return; }
    if (gjob >= GJ_VIEW && gjob != GJ_HOURS && gjob != GJ_PROFILE && !M.s.group_code[0]) { gjob = GJ_NONE; return; }
    switch (gjob) {
    case GJ_REGISTER: groups_profile(&M.s, my_acc(), body, sizeof body); snprintf(url, sizeof url, "%s/v1/members", gbase); ghttp = plat_http_send("POST", url, 0, body); break;
    case GJ_CREATE: { char nm[80]; snprintf(nm, sizeof nm, "%s", g_new_group[0] ? g_new_group : T("Grupo", "Group"));
        char e[100]; int k = 0; e[k++] = '"'; for (const char *c = nm; *c && k < 96; c++) { if (*c == '"' || *c == '\\') e[k++] = '\\'; e[k++] = *c; } e[k++] = '"'; e[k] = 0;
        snprintf(body, sizeof body, "{\"name\":%s}", e); snprintf(url, sizeof url, "%s/v1/groups", gbase); ghttp = plat_http_send("POST", url, tok, body); break; }
    case GJ_JOIN: snprintf(url, sizeof url, "%s/v1/groups/%s/join", gbase, g_code_in); ghttp = plat_http_send("POST", url, tok, "{}"); break;
    case GJ_VIEW: snprintf(url, sizeof url, "%s/v1/groups/%s?week=%s", gbase, M.s.group_code, wk); ghttp = plat_http_get(url, tok); break;
    case GJ_HOURS: clock_sync(&M.s, now); focus_to_send(&M.s, g_week, &g_minutes);
        snprintf(body, sizeof body, "{\"week\":\"%s\",\"minutes\":%d}", g_week, g_minutes);
        snprintf(url, sizeof url, "%s/v1/hours", gbase); ghttp = plat_http_send("POST", url, tok, body); break;
    case GJ_PROFILE: groups_profile(&M.s, my_acc(), body, sizeof body); str_copy(g_last_profile, body, sizeof g_last_profile);
        snprintf(url, sizeof url, "%s/v1/members/me", gbase); ghttp = plat_http_send("PUT", url, tok, body); break;
    case GJ_BET: snprintf(body, sizeof body, "{\"week\":\"%s\",\"goal\":%d,\"bet\":%d}", wk, g_goal_h * 60, g_bet);
        snprintf(url, sizeof url, "%s/v1/groups/%s/bets", gbase, M.s.group_code); ghttp = plat_http_send("POST", url, tok, body); break;
    case GJ_CLAIM: str_copy(g_week, bet_oldest(&M.s), sizeof g_week); snprintf(body, sizeof body, "{\"week\":\"%s\"}", g_week);
        snprintf(url, sizeof url, "%s/v1/groups/%s/claim", gbase, M.s.group_code); ghttp = plat_http_send("POST", url, tok, body); break;
    case GJ_LEAVE: snprintf(url, sizeof url, "%s/v1/groups/%s/leave", gbase, M.s.group_code); ghttp = plat_http_send("POST", url, tok, "{}"); break;
    }
    if (!ghttp) gjob = GJ_NONE;
}
static void g_finish(HttpResp *r, i64 now) {
    char err[32]; groups_error(r->body, err, sizeof err);
    int st = r->status; int job = gjob; gjob = GJ_NONE; ghttp = 0;
    if (st == 0) {
        if (job != GJ_HOURS && job != GJ_PROFILE && job != GJ_CLAIM) g_say(T("El servidor de grupos no respondió. ¿Hay internet?", "The groups server did not answer. Is the internet on?"), true);
        ngq = 0; g_busy_view = false; free(r->body); return;
    }
    if (st == 401 && job != GJ_REGISTER) {               // the server forgot us: start again
        M.s.token[0] = 0; bets_forget(&M.s); changed(); ngq = 0;
        g_say(T("El servidor ya no te reconoce. Vuelve a crear o unirte a un grupo.", "The server no longer knows you. Make or join a group again."), true);
        M.s.group_code[0] = 0; gv_ok = false; free(r->body); return;
    }
    switch (job) {
    case GJ_REGISTER:
        if (st == 201 && groups_read_token(r->body, M.s.token, sizeof M.s.token)) changed();
        else { g_say(T("No se pudo crear tu cuenta de grupos. Revisa tu nombre.", "Could not make your groups account. Check your name."), true); ngq = 0; }
        break;
    case GJ_CREATE: case GJ_JOIN:
        if ((st == 200 || st == 201) && groups_read_group(r->body, M.s.group_code, M.s.group_name, sizeof M.s.group_name)) {
            changed(); g_msg[0] = 0; g_enqueue(GJ_HOURS); g_enqueue(GJ_VIEW);
        } else if (!strcmp(err, "full")) g_say(T("Ese grupo ya está lleno (20 personas).", "That group is full (20 people)."), true);
        else if (!strcmp(err, "group")) g_say(T("No hay ningún grupo con ese código. Revisa las letras.", "There is no group with that code. Check the letters."), true);
        else g_say(T("El servidor de grupos respondió algo raro. Prueba otra vez en un rato.", "The groups server answered something odd. Try again in a while."), true);
        break;
    case GJ_VIEW:
        g_busy_view = false;
        if (st == 200 && groups_read_view(r->body, &gv)) { gv_ok = true; if (gv.name[0] && strcmp(gv.name, M.s.group_name)) { str_copy(M.s.group_name, gv.name, sizeof M.s.group_name); changed(); } }
        else if (st == 403 || st == 404) { M.s.group_code[0] = 0; bets_forget(&M.s); gv_ok = false; changed(); g_say(T("Ya no estás en ese grupo.", "You are no longer in that group."), true); }
        break;
    case GJ_HOURS:
        if (focus_answer(&M.s, g_week, g_minutes, st) && ngq < 12) { memmove(gq + 1, gq, sizeof(int) * (size_t)ngq++); gq[0] = GJ_HOURS; }   // now this week's
        if (st == 200 || st == 400) changed();
        break;
    case GJ_PROFILE: break;
    case GJ_BET:
        if (st == 201) {
            M.s.coins -= g_bet; if (M.s.coins < 0) M.s.coins = 0;
            bet_placed(&M.s, g_week, g_bet, g_goal_h * 60); changed();
            g_say(T("Listo, tu apuesta ya está. Se reparte el martes.", "Done, your bet is in. It is shared out on Tuesday."), false);
            g_enqueue(GJ_VIEW);
        } else if (!strcmp(err, "already")) g_say(T("Ya apostaste esta semana.", "You already bet this week."), true);
        else g_say(T("No se pudo apostar. Prueba otra vez en un rato.", "Could not place the bet. Try again in a while."), true);
        break;
    case GJ_CLAIM: {
        Claim c;
        if (st == 200 && groups_read_claim(r->body, &c)) {
            char b[200];
            if (c.payout > 0) { M.s.coins += c.payout; snprintf(b, sizeof b, T("Cumpliste tu reto: te tocan %d croquetas.", "You met your goal: %d croquetas for you."), c.payout); say(b); }
            else if (c.had_bet && !c.already) { snprintf(b, sizeof b, T("Esta vez no llegaste a tu meta; las %d croquetas se las llevan los demás.", "You did not reach your goal this time; your %d croquetas go to the others."), c.bet); say(b); }
            bet_collected(&M.s, g_week); changed();
            if (bet_due(&M.s, now)) g_enqueue(GJ_CLAIM);    // there was more than one
        }                                                   // 400 "open": the week has not closed for the server yet
        break;
    }
    case GJ_LEAVE:
        if (st == 200) { M.s.group_code[0] = M.s.group_name[0] = 0; bets_forget(&M.s); gv_ok = false; changed(); g_msg[0] = 0; }
        break;
    }
    free(r->body);
}
static void groups_tick(uint32_t ms, i64 now) {
    if (gjob) { HttpResp r; if (plat_http_take(ghttp, &r)) g_finish(&r, now); }
    if (M.s.token[0]) {
        clock_sync(&M.s, now);
        if (focus_unsent(&M.s) && ms - g_hours_at > 10 * 60000) { g_hours_at = ms; g_enqueue(GJ_HOURS); }
        if (M.s.group_code[0] && bet_due(&M.s, now) && ms - g_claim_at > 30 * 60000) { g_claim_at = ms; g_enqueue(GJ_CLAIM); }
        if (ms - g_profile_at > 30 * 60000) {
            g_profile_at = ms;
            char p[200]; groups_profile(&M.s, my_acc(), p, sizeof p);
            if (strcmp(p, g_last_profile)) g_enqueue(GJ_PROFILE);
        }
    }
    g_start(now);
}

// ---- checks of your own files ----------------------------------------------------------
static bool check_local(Task *t, i64 now) {
    if (t->state != ST_PENDING || !t->path[0]) return false;
    bool dir; i64 mt, sz;
    if (t->free == FREE_FILE) {
        bool ok = plat_stat(t->path, &dir, &mt, &sz);
        if (file_done(t->created, ok && !dir, mt, sz)) { task_finish(&M, t, HOW_FILE, now); return true; }
    } else if (t->free == FREE_COMMIT) {
        char dotgit[PATH_MAX_NM + 8], logp[PATH_MAX_NM + 40];
        snprintf(dotgit, sizeof dotgit, "%s/.git", t->path);
        if (!plat_stat(dotgit, &dir, &mt, &sz)) return false;
        char *txt = dir ? 0 : plat_read_file(dotgit, 0);
        bool ok = git_log_path(t->path, !dir, txt, logp, sizeof logp);
        free(txt);
        if (!ok || !plat_stat(logp, &dir, &mt, &sz) || mt <= t->created) return false;
        char *log = plat_read_file(logp, 0);
        bool done = gitlog_commit_after(log, t->created);
        free(log);
        if (done) { task_finish(&M, t, HOW_COMMIT, now); return true; }
    }
    return false;
}

// ---- the cat on covered windows ------------------------------------------------------------
int app_who(void) { return M.s.who; }
static void cat_set_anim(Cat *k, int anim, uint32_t now) {
    k->anim = anim; k->frame = 0;
    k->next = now + spr_anim(M.s.who, anim)->ms[0];
}
void cat_start(Cat *k, uint32_t now) { memset(k, 0, sizeof *k); k->started = true; k->since = now; cat_set_anim(k, AN_LLEGAR, now); }
void cat_poke(Cat *k, uint32_t now) {
    if (k->leaving || k->anim == AN_LLEGAR) return;
    k->since = now;
    if (k->anim != AN_MOLESTO) cat_set_anim(k, AN_MOLESTO, now);
}
void cat_leave(Cat *k, uint32_t now) { if (!k->leaving) { k->leaving = true; cat_set_anim(k, AN_IRSE, now); } }
bool cat_step(Cat *k, uint32_t now) {
    if (k->gone) return false;
    bool moved = false;
    while ((int32_t)(now - k->next) >= 0) {
        const SprSet *s = spr_anim(M.s.who, k->anim);
        moved = true;
        if (k->frame + 1 < s->n) { k->frame++; k->next += s->ms[k->frame]; continue; }
        // the end of a one-time animation
        if (k->anim == AN_IRSE) { k->gone = true; return true; }
        if (k->anim == AN_LLEGAR || k->anim == AN_MOLESTO) { cat_set_anim(k, AN_ECHADO, now); continue; }
        if (k->anim == AN_ECHADO && now - k->since > 90000) { cat_set_anim(k, AN_DORMIDO, now); continue; }
        k->frame = 0; k->next += s->ms[0];
        if ((int32_t)(now - k->next) > 2000) k->next = now + s->ms[0];   // after sleep, do not race to catch up
    }
    return moved;
}
// What your cat wears and sleeps on (Luna keeps her bandana).
static int my_acc(void) { return worn_acc(&M.s); }     // Luna wears what fits her (sprites know)
static int my_bed(void) { return worn_bed(&M.s); }
void cat_draw(Canvas *c, const Cat *k) {
    clear(c, 0);
    if (k->gone) return;
    const SprSet *s = spr_anim(M.s.who, k->anim);
    int x = (CAT_W - s->w) / 2, y = CAT_EDGE - s->ay;
    bool lying = k->anim == AN_ECHADO || k->anim == AN_MOLESTO || k->anim == AN_DORMIDO;
    const SprBed *b = lying ? spr_bed(my_bed()) : 0;
    if (b) spr_draw(c, b->back, 0, x + b->bx, CAT_EDGE + b->by, false);
    spr_draw_dressed(c, s, k->frame, x, y, false, my_acc());
    if (b && b->front) spr_draw(c, b->front, 0, x + b->fx, CAT_EDGE + b->fy, false);
}

bool app_blocking(void) { return should_block(&M, plat_now()); }
bool app_blocks(const char *id) {
    const char *me = plat_self_id();
    if (me && !strcmp(id, me)) return false;
    for (int i = 0; i < M.s.apps; i++) {
        const char *a = M.s.app[i].id, *b = id;
        while (*a && *b && (*a | 32) == (*b | 32)) a++, b++;
        if (!*a && !*b) return true;
    }
    return false;
}

static int screen;
enum { S_HOME, S_TASK, S_NEW, S_SETTINGS, S_APPS, S_WITNESS, S_CAL, S_EXIT, S_LUNA, S_WELCOME, S_PLAN, S_BLOCK, S_SHOP, S_FRIENDS, S_WEEK, S_REPEATS };
static void go(int s);
static int open_task;
void app_poked(void) { if (screen != S_TASK && screen != S_NEW && screen != S_EXIT) go(S_HOME); plat_show_main(); }

void app_card(Canvas *c) {
    clear(c, 0);
    Canvas *keep = ui.c; ui.c = c; int ks = ui.scroll; ui.scroll = 0;
    box(c, 0, 0, CARD_W, CARD_H, CREAM, INK);
    rect(c, 1, CARD_H - 3, CARD_W - 2, 2, SHADOW);                 // the lip
    // the top band
    rect(c, 1, 1, CARD_W - 2, 20, ACCENT);
    hline(c, 2, 1, CARD_W - 4, LIGHTER(ACCENT));
    hline(c, 1, 21, CARD_W - 2, INK);
    put(c, 1, 1, INK); put(c, CARD_W - 2, 1, INK);
    const char *head = T("Ahora no.", "Not now.");
    text(c, head, 10, 7, CREAM);
    i64 now = plat_now();
    int n = pending_now(&M, now);
    char b[160];
    snprintf(b, sizeof b, n == 1 ? T("Te falta 1 pendiente:", "You have 1 thing left:") : T("Te faltan %d pendientes:", "You have %d things left:"), n);
    text(c, b, 10, 29, INK);
    int y = 43, shown = 0;
    for (int i = 0; i < M.n && shown < 2; i++) if (task_counts(&M, &M.t[i], now)) {
        rect(c, 12, y + 3, 3, 3, ACCENT);
        text(c, text_fit(M.t[i].title, CARD_W - 32, b, sizeof b), 20, y, INK); y += 12; shown++;
    }
    if (n > 2) { snprintf(b, sizeof b, T("y %d más", "and %d more"), n - 2); text(c, b, 20, y, MUTED); }
    hline(c, 10, CARD_H - 32, CARD_W - 20, SHADOW);
    text(c, T("Clic aquí para abrir Not Meow.", "Click here to open Not Meow."), 10, CARD_H - 27, MUTED);
    text(c, T("Arriba puedes cerrar o minimizar la ventana.", "You can close or minimize the window up top."), 10, CARD_H - 16, MUTED);
    ui.c = keep; ui.scroll = ks;
}

// ---- screens -------------------------------------------------------------------------
static int content_h;              // how tall the screen was, for scrolling
static char msg[200]; static uint32_t msg_until;
static void say(const char *s) { str_copy(msg, s, sizeof msg); msg_until = plat_ticks() + 5000; }

// new task form
static struct { char title[TITLE_MAX]; int kind, free, minutes, day, witness, wait; char clock[8]; char path[PATH_MAX_NM]; char link[URL_MAX]; char source[96]; } nt;
// settings form
static char f_start[8], f_end[8];
// witness setup
static struct { char name[48], secret[40], test[16]; int stage; bool tested; } wz;
static AppRef running[64]; static int nrunning;
static char code_in[16]; static int confirm_delete; static uint32_t exit_since; static bool exit_then_quit;
static uint32_t give_since;                    // when the first click on "give up" was
static bool luna_pending;
static int week_back; static bool week_news;   // the summary: how many weeks back; last week's was just announced
static int konami_step;
static int wel, apps_back = S_SETTINGS;       // the first-run guide: which step; where "Done" on the apps screen goes
// "when you do it": not planned, at a time, or in a block
enum { PLAN_NONE, PLAN_TIME, PLAN_BLOCK };
typedef struct { int mode, day, block; char clock[8]; } Plan;
static Plan np;                                // the plan on the new task screen and the plan screen
static bool nt_repeat; static int nt_days;     // the new task repeats, and on which days
static int rep_back = S_SETTINGS;              // where Back on the repeating tasks goes
static bool nt_keep;                           // coming back to the new task screen: keep what was typed
// the block editor
static struct { int id, once, days, day, work, rest; char name[40], start[8], end[8]; bool pick[TASKS_MAX]; int back; } bz;

// Up up down down left right left right B A, anywhere outside a text field.
static void konami(const Input *in) {
    if (ui.focus) { konami_step = 0; return; }
    int k = in->key == KEY_UP ? KONAMI_UP : in->key == KEY_DOWN ? KONAMI_DOWN : in->key == KEY_LEFT ? KONAMI_LEFT
          : in->key == KEY_RIGHT ? KONAMI_RIGHT : in->key ? KONAMI_OTHER : -1;
    if (k >= 0) konami_step = konami_feed(konami_step, k);
    for (const char *t = in->text; *t && konami_step < KONAMI_DONE; t++)
        konami_step = konami_feed(konami_step, (*t | 32) == 'b' ? KONAMI_B : (*t | 32) == 'a' ? KONAMI_A : KONAMI_OTHER);
    if (konami_step == KONAMI_DONE) {
        konami_step = 0;
        if (!M.s.luna) { M.s.luna = true; M.s.luna_seen = true; changed(); }
        go(S_LUNA);
    }
}

static void plan_load(const Task *t, i64 now);
static void block_load(int id, int back);
static void go(int s) {
    screen = s; ui.scroll = 0; ui.focus = ui.focus_next = 0; confirm_delete = 0;
    if (s == S_NEW && !nt_keep) {
        memset(&nt, 0, sizeof nt); nt.kind = KIND_DELIVER; nt.free = FREE_FILE; nt.minutes = 25; nt.wait = 30; nt.day = 1;
        strcpy(nt.clock, "23:59"); nt_repeat = false; nt_days = 0x3E;
        plan_load(0, plat_now());
    }
    nt_keep = false;
    if (s == S_PLAN) plan_load(task_find(&M, open_task), plat_now());
    if (s == S_SETTINGS) { fmt_clock(M.s.day_start, f_start); fmt_clock(M.s.day_end, f_end); }
    if (s == S_APPS) nrunning = plat_running_apps(running, 64);
    if (s == S_WITNESS) memset(&wz, 0, sizeof wz);
    if (s == S_CAL && M.s.ical_url[0] && (ncal < 0 || plat_ticks() - cal_at > 600000)) { ncal = -1; ical_msg[0] = 0; enqueue(JOB_ICAL, 0); }
    if (s == S_EXIT) exit_since = plat_ticks();
    if (s == S_TASK) code_in[0] = 0;
    if (s == S_WEEK) { week_back = week_news ? 1 : 0; week_news = false; }
    if (s == S_SETTINGS) apps_back = S_SETTINGS;
    if (s == S_FRIENDS && M.s.token[0] && M.s.group_code[0]) { g_enqueue(GJ_HOURS); g_enqueue(GJ_VIEW); g_busy_view = !gv_ok; }
}

static const SprSet *icon_for(const Task *t) {
    static const int ic[] = { IC_TIMER, IC_ARCHIVO, IC_ESCUELA, IC_COMMIT, IC_TESTIGO };
    return spr_icon(t->state == ST_DONE ? IC_LISTO : ic[t->free]);
}
static void draw_icon(const SprSet *s, int x, int y) { spr_draw(ui.c, s, 0, x, y - ui.scroll, false); }
static const char *free_name(int f) {
    switch (f) {
    case FREE_TIMER: return T("Timer", "Timer");
    case FREE_FILE: return T("Archivo", "File");
    case FREE_CANVAS: return "Canvas";
    case FREE_COMMIT: return "Commit";
    default: return T("Testigo", "Witness");
    }
}
// The band at the top of every screen but the first.
// The window has no system frame: the band along the top is where you drag it from.
static int drag_h;
static void band(int y, int h, bool bottom_edge) {
    if (y == 0) drag_h = h;
    rect(ui.c, 0, y, APP_W, h, HEAD);
    if (bottom_edge) { hline(ui.c, 0, y + h, APP_W, MUTED); }
    else { hline(ui.c, 0, y - 1, APP_W, MUTED); }
}
static void back_button(void) {
    const char *lab = T("Volver", "Back");
    int w = text_w(lab) + 20;
    bool over = hit(6, 7, w, 18);
    if (button(6, 7, w, 18, "", B_QUIET) || ui.in->key == KEY_ESC) {
        if (screen == S_PLAN) go(S_TASK);
        else if (screen == S_BLOCK) { if (bz.back == S_NEW) nt_keep = true; go(bz.back); }
        else if (screen == S_REPEATS) go(rep_back);
        else go(S_HOME);
    }
    // a small pixel arrow, then the word
    int ax = 11, ay = 15 + (over && ui.in->down ? 1 : 0);
    for (int i = 0; i < 4; i++) { put(ui.c, ax + i, ay - i, INK); put(ui.c, ax + i, ay + i, INK); put(ui.c, ax + i + 1, ay - i, INK); put(ui.c, ax + i + 1, ay + i, INK); }
    text(ui.c, lab, ax + 9, ay - 4, INK);
}
static void title_bar(const char *s) {
    band(0, 31, true);
    back_button();
    int x = 6 + text_w(T("Volver", "Back")) + 20 + 8;
    rect(ui.c, x - 5, 10, 1, 12, MUTED);
    text(ui.c, s, x + 2, 12, INK);
}
static void footer(void) { band(APP_H - 34, 34, false); }
// The cat keeps you company in the empty corner of a screen.
static void corner_cat(int emo) {
    const SprSet *cat = spr_sit(M.s.who, emo);
    Canvas one = canvas_new(cat->w, cat->h); clear(&one, 0);
    spr_draw_dressed(&one, cat, 0, 0, 0, false, my_acc());
    int S = 2, x0 = APP_W - 12 - cat->w * S, y0 = APP_H - 10 - cat->h * S;
    for (int x = 2; x < cat->w * S - 2; x++) put(ui.c, x0 + x, y0 + cat->h * S, SHADOW);   // its shadow
    for (int y = 0; y < cat->h; y++) for (int x = 0; x < cat->w; x++) { u32 v = one.px[y * cat->w + x]; if (v >> 24) rect(ui.c, x0 + x * S, y0 + y * S, S, S, v); }
    canvas_free(&one);
}

// ---- planning: when you do a task, and work blocks ----------------------------------
static const char *block_title(const Block *b) { return b->name[0] ? b->name : T("Bloque sin nombre", "Unnamed block"); }
static void fmt_end(int mins, char *out) { if (mins >= 1440) strcpy(out, "24:00"); else fmt_clock(mins, out); }
// Days of the week in words, as they go inside a sentence (each day's bit as in Block.days).
static void days_words(int days, char *out, int cap) {
    static const char *dES[] = { "dom", "lun", "mar", "mié", "jue", "vie", "sáb" }, *dEN[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    char w[96] = "";
    if (days == 0x7F) str_copy(w, T("todos los días", "every day"), sizeof w);
    else if (days == 0x3E) str_copy(w, T("entre semana", "weekdays"), sizeof w);
    else if (days == 0x41) str_copy(w, T("fines de semana", "weekends"), sizeof w);
    else {
        int total = 0, n = 0;
        for (int i = 0; i < 7; i++) total += (days >> i) & 1;
        for (int k = 1; k <= 7; k++) {
            int i = k % 7;
            if (!((days >> i) & 1)) continue;
            if (n++) strcat(w, n == total ? T(" y ", " and ") : ", ");
            strcat(w, es() ? dES[i] : dEN[i]);
        }
        if (!total) str_copy(w, T("ningún día", "no day"), sizeof w);
    }
    str_copy(out, w, (size_t)cap);
}
// The seven day buttons, Monday first: each one w wide, step apart.
static void day_buttons(int x0, int y, int w, int step, int *days) {
    static const char *lES[] = { "D", "L", "M", "M", "J", "V", "S" }, *lEN[] = { "S", "M", "T", "W", "T", "F", "S" };
    for (int k = 0; k < 7; k++) {
        int i = (k + 1) % 7, x = x0 + k * step;
        bool on = (*days >> i) & 1, over = hit(x, y, w, 15);
        if (over) ui.hand = true;
        box(ui.c, x, y - ui.scroll, w, 15, on ? INK : over ? WHITE : CREAM, INK);
        if (!on) rect(ui.c, x + 1, y - ui.scroll + 12, w - 2, 2, SHADOW);
        const char *l = es() ? lES[i] : lEN[i];
        text(ui.c, l, x + (w - text_w(l)) / 2, y - ui.scroll + 3, on ? CREAM : INK);
        if (over && ui.in->pressed) *days ^= 1 << i;
    }
}
static void block_words(const Block *b, i64 now, char *out, int cap) {
    char days[96];
    if (b->date) fmt_day(time_of(b->date / 10000, b->date / 100 % 100, b->date % 100, 12, 0, 0), now, days, sizeof days);
    else days_words(b->days, days, sizeof days);
    if (days[0] >= 'a' && days[0] <= 'z') days[0] = (char)(days[0] - 32);
    char a[8], z[8]; fmt_clock(b->start, a); fmt_end(b->end, z);
    if (b->rest > 0) snprintf(out, (size_t)cap, T("%s, %s a %s · %d min y %d de descanso", "%s, %s to %s · %d min, %d off"), days, a, z, b->work, b->rest);
    else snprintf(out, (size_t)cap, T("%s, %s a %s · sin descansos", "%s, %s to %s · no breaks"), days, a, z);
}
static void plan_load(const Task *t, i64 now) {
    memset(&np, 0, sizeof np);
    strcpy(np.clock, "17:00");
    if (M.s.blocks) np.block = M.s.block[0].id;
    if (!t) return;
    if (t->block && block_find(&M.s, t->block)) { np.mode = PLAN_BLOCK; np.block = t->block; }
    else if (t->plan_at) {
        np.mode = PLAN_TIME;
        np.day = days_apart(now, t->plan_at); if (np.day < 0) np.day = 0;
        When w = when_of(t->plan_at); fmt_clock(w.h * 60 + w.mi, np.clock);
    }
}
static i64 plan_time(const Plan *p, i64 now) {          // -1 when the time cannot be read
    int mins = parse_hhmm(p->clock);
    if (mins < 0) return -1;
    if (mins >= 1440) mins = 1439;
    When w = when_of(day_start_of(now) + (i64)p->day * 86400 + 43200);
    return time_of(w.y, w.mo, w.d, mins / 60, mins % 60, 0);
}
// Puts the plan on the task. Returns what to tell the person when it cannot.
static const char *plan_apply(Task *t, const Plan *p, i64 now) {
    if (p->mode == PLAN_TIME) {
        i64 at = plan_time(p, now);
        if (at < 0) return T("La hora no se entiende. Usa algo como 17:00.", "That time is not valid. Use something like 5:00 pm.");
        if (t->kind == KIND_DELIVER && at >= t->due) return T("Esa hora es después de la entrega.", "That is after it is due.");
        t->plan_at = at; t->block = 0;
    } else if (p->mode == PLAN_BLOCK) {
        if (!block_find(&M.s, p->block)) return T("Elige un bloque.", "Pick a block.");
        t->block = p->block; t->plan_at = 0;
    } else { t->plan_at = 0; t->block = 0; }
    return 0;
}
// How a task is planned, in words.
static void plan_words(const Task *t, i64 now, char *out, int cap) {
    char w[64];
    const Block *b = block_find(&M.s, t->block);
    bool counts = task_counts(&M, t, now);
    if (b) snprintf(out, (size_t)cap, counts && block_phase(b, now, 0) == PH_WORK ? T("En el bloque %s: es turno de trabajo.", "In the block %s: it is a work turn.")
                                                                              : T("En el bloque %s: el gato tapa en sus turnos de trabajo.", "In the block %s: the cat covers in its work turns."), block_title(b));
    else if (t->plan_at) { fmt_when(t->plan_at, now, w, sizeof w); snprintf(out, (size_t)cap, T("La planeaste para %s.", "You planned it for %s."), w); }
    else if (t->kind == KIND_TIME) str_copy(out, T("Sin planear: el gato tapa todo ese día.", "Not planned: the cat covers all that day."), (size_t)cap);
    else { fmt_when(task_from(&M, t), now, w, sizeof w); snprintf(out, (size_t)cap, T("Sin planear: el gato tapa desde %s.", "Not planned: the cat covers from %s."), w); }
}
// The "when you will do it" part of a form. fixed_day >= 0: a time task, its day is set.
static int plan_widget(int y, Plan *p, i64 now, int kind, int fixed_day) {
    char b[200];
    label(12, y, T("Cuándo la haces", "When you will do it"), MUTED); y += 12;
    const char *modes[] = { T("Sin planear", "Not planned"), T("A una hora", "At a time"), T("En un bloque", "In a block") };
    chips(12, y, modes, 3, &p->mode); y += 20;
    if (p->mode == PLAN_TIME) {
        if (fixed_day < 0) { char d[48]; fmt_day(day_start_of(now) + (i64)p->day * 86400 + 43200, now, d, sizeof d); stepper(12, y, 170, d, &p->day, 0, 120, 1); }
        else { p->day = fixed_day; label(12, y + 4, T("Ese día, a las", "That day, at"), INK); }
        field(13, 190, y, 60, p->clock, sizeof p->clock, "17:00", false);
        y += 22;
        i64 at = plan_time(p, now);
        const char *s = at >= 0 && !in_hours(&M.s, at) ? T("Esa hora está fuera del horario de oficina: empezará a tapar cuando empiece.", "That is outside office hours: it starts covering when office hours begin.")
                                                       : T("El gato tapa desde esa hora hasta que la acabes.", "The cat covers from then until you finish it.");
        y += wrap(12, y, APP_W - 24, s, MUTED, 3);
    } else if (p->mode == PLAN_BLOCK) {
        if (!M.s.blocks) {
            y += wrap(12, y, APP_W - 24, T("Aún no tienes bloques de trabajo: un rato con varias tareas y descansos de por medio.", "You have no work blocks yet: a stretch of time for several tasks, with breaks in between."), MUTED, 3) + 4;
            if (button(12, y, 120, 18, T("Crear un bloque", "Make a block"), B_PLAIN)) { block_load(0, screen); go(S_BLOCK); return y; }
            y += 20;
        } else {
            int i = 0;
            for (int k = 0; k < M.s.blocks; k++) if (M.s.block[k].id == p->block) i = k;
            stepper(12, y, 200, block_title(&M.s.block[i]), &i, 0, M.s.blocks - 1, 1);
            p->block = M.s.block[i].id;
            if (link_text(226, y + 4, T("Nuevo", "New"))) { block_load(0, screen); go(S_BLOCK); return y; }
            y += 20;
            block_words(&M.s.block[i], now, b, sizeof b);
            y += wrap(12, y, APP_W - 24, b, MUTED, 2);
        }
    } else {
        if (kind == KIND_TIME) str_copy(b, T("El gato tapa todo ese día, dentro del horario de oficina.", "The cat covers all that day, inside office hours."), sizeof b);
        else snprintf(b, sizeof b, T("El gato tapa solo en las últimas %d horas antes de la entrega.", "The cat only covers in the last %d hours before it is due."), M.s.net_hours);
        y += wrap(12, y, APP_W - 24, b, MUTED, 3);
    }
    return y;
}
// the block editor
static int bz_picked[TASKS_MAX], bz_npicked;
static bool bz_has(int id) { for (int i = 0; i < bz_npicked; i++) if (bz_picked[i] == id) return true; return false; }
static void bz_set(int id, bool on) {
    for (int i = 0; i < bz_npicked; i++) if (bz_picked[i] == id) { if (!on) bz_picked[i] = bz_picked[--bz_npicked]; return; }
    if (on && bz_npicked < TASKS_MAX) bz_picked[bz_npicked++] = id;
}
static void block_load(int id, int back) {
    memset(&bz, 0, sizeof bz); bz_npicked = 0;
    bz.back = back;
    Block def = { 0 }; def.start = 16 * 60; def.end = 19 * 60; def.work = 50; def.rest = 10; def.days = 0x3E;
    const Block *b = block_find(&M.s, id);
    if (b) bz.id = id; else b = &def;
    str_copy(bz.name, b->name, sizeof bz.name);
    bz.once = b->date != 0;
    bz.days = b->days ? b->days : 0x3E;
    if (b->date) { bz.day = days_apart(plat_now(), time_of(b->date / 10000, b->date / 100 % 100, b->date % 100, 12, 0, 0)); if (bz.day < 0) bz.day = 0; }
    fmt_clock(b->start, bz.start); fmt_end(b->end, bz.end);
    bz.work = b->work; bz.rest = b->rest;
    for (int i = 0; i < M.n; i++) if (bz.id && M.t[i].block == bz.id) bz_set(M.t[i].id, true);
}

// One croqueta, 7x5, for the count of them.
static void croqueta(int x, int y) {
    static const char *rows[] = { ".kkkkk.", "khllhhk", "khhhhhk", ".kkkkk." };
    for (int r = 0; r < 4; r++) for (int k = 0; k < 7; k++) {
        char ch = rows[r][k];
        if (ch != '.') put(ui.c, x + k, y + r - ui.scroll, ch == 'k' ? INK : ch == 'l' ? 0xFFD2AE8Eu : 0xFF7E5440u);
    }
}

// The strip over the bottom buttons when there is a new version.
static bool up_strip_shown(void) { return ups == UPS_NEWER || ups == UPS_GETTING || ups == UPS_READY || ups == UPS_FAILED; }
static void update_strip(int y, bool block) {
    Canvas *c = ui.c; char b[160];
    const char *btn = 0;
    if (ups == UPS_FAILED) { snprintf(b, sizeof b, T("No se pudo instalar la %s.", "Could not install %s."), upi.version); btn = T("Descargar", "Download"); }
    else if (block) snprintf(b, sizeof b, T("La %s se instala cuando el gato se levante.", "%s installs once the cat gets up."), upi.version);
    else if (up_now && ups == UPS_GETTING) snprintf(b, sizeof b, T("Descargando la %s...", "Downloading %s..."), upi.version);
    else if (up_now) snprintf(b, sizeof b, "%s", T("Reiniciando...", "Restarting..."));
    else { snprintf(b, sizeof b, T("Versión nueva: %s", "New version: %s"), upi.version); btn = up_can_install() ? T("Actualizar", "Update") : T("Descargar", "Download"); }
    box(c, 8, y, APP_W - 16, 22, VANILLA, INK);
    int bw = btn ? text_w(btn) + 16 : 0;
    char tb[200];
    text(c, text_fit(b, APP_W - 34 - bw, tb, sizeof tb), 15, y + 7, INK);
    if (btn && button(APP_W - 12 - bw, y + 3, bw, 16, btn, B_MAIN)) up_press();
}

// The way to the week's summary that is always there, next to the name: three little bars and its word.
static bool week_link(void) {
    const char *lab = T("Semana", "Week");
    int w = 11 + text_w(lab), x = APP_W - WIN_BUTTONS_W - 6 - 62 - 10 - w;
    bool over = hit(x - 3, 9, w + 6, 14);
    if (over) ui.hand = true;
    u32 col = over ? ACCENT : MUTED;
    rect(ui.c, x, 16, 2, 3, col); rect(ui.c, x + 3, 12, 2, 7, col); rect(ui.c, x + 6, 14, 2, 5, col);
    text(ui.c, lab, x + 11, 12, over ? ACCENT : INK);
    return over && ui.in->pressed;
}
static void home(i64 now) {
    // the cat and how things stand
    bool block = should_block(&M, now), hours = in_hours(&M.s, now);
    int n = pending_now(&M, now);
    int emo = !hours && !block ? EMO_SUENO : block ? EMO_MOLESTO : n ? EMO_NEUTRAL : EMO_CONTENTO;
    i64 rest_until = 0;
    const Block *bw = M.s.apps && now >= M.s.pause_until ? block_working(&M, now) : 0;
    const Block *br = !block && M.s.apps && now >= M.s.pause_until ? block_resting(&M, now, &rest_until) : 0;
    const SprSet *cat = spr_sit(M.s.who, emo);
    band(0, 44, true);
    spr_draw_dressed(ui.c, cat, 0, 10, 45 - cat->h, false, my_acc());
    text(ui.c, "Not Meow", 52, 12, INK);
    char b[200];
    int cx = 52;
    if (M.s.streak) {
        draw_icon(spr_icon(IC_HUELLA), 52, 26);
        snprintf(b, sizeof b, M.s.streak == 1 ? T("1 día", "1 day") : T("%d días", "%d days"), M.s.streak);
        bool over = hit(50, 24, 22 + text_w(b), 14);       // a press opens the week's summary
        if (over) ui.hand = true;
        text(ui.c, b, 70, 27, over ? INK : MUTED);
        if (over && ui.in->pressed) { go(S_WEEK); return; }
        cx = 70 + text_w(b) + 10;
    }
    {   // the croquetas: a press opens the shop
        snprintf(b, sizeof b, "%d", M.s.coins);
        int w = 9 + text_w(b);
        bool over = hit(cx - 2, 24, w + 4, 14);
        if (over) ui.hand = true;
        croqueta(cx, 28);
        text(ui.c, b, cx + 10, 27, over ? INK : MUTED);
        if (over && ui.in->pressed) { go(S_SHOP); return; }
    }
    if (button(APP_W - WIN_BUTTONS_W - 6 - 62, 12, 62, 18, T("Ajustes", "Settings"), B_PLAIN)) go(S_SETTINGS);
    if (week_link()) { go(S_WEEK); return; }
    const char *state;
    if (!M.s.apps) state = T("Primero elige qué apps tapa el gato.", "First choose which apps the cat covers.");
    else if (now < M.s.pause_until) { char t2[8]; When w = when_of(M.s.pause_until); fmt_clock(w.h * 60 + w.mi, t2); snprintf(b, sizeof b, T("Saliste por emergencia. El gato vuelve a las %s.", "You used the emergency exit. The cat is back at %s."), t2); state = b; }
    else if (bw) { i64 u = 0; block_phase(bw, now, &u); char t2[8]; When w = when_of(u); fmt_clock(w.h * 60 + w.mi, t2); snprintf(b, sizeof b, T("Turno de trabajo en %s hasta las %s.", "Work turn in %s until %s."), block_title(bw), t2); state = b; }
    else if (br) { char t2[8]; When w = when_of(rest_until); fmt_clock(w.h * 60 + w.mi, t2); snprintf(b, sizeof b, T("Descanso en %s hasta las %s. El gato te deja libre.", "Break in %s until %s. The cat leaves you alone."), block_title(br), t2); state = b; }
    else if (!hours) state = T("Fuera del horario de oficina. El gato duerme.", "Outside office hours. The cat is asleep.");
    else if (block) state = n == 1 ? T("El gato está echado en tus apps hasta que acabes esto.", "The cat is lying on your apps until you finish this.") : T("El gato está echado en tus apps hasta que acabes esto.", "The cat is lying on your apps until you finish these.");
    else if (M.n) state = T("Nada pendiente por ahora. Tus apps están libres.", "Nothing due right now. Your apps are free.");
    else state = T("Agrega lo que tienes que hacer y el gato se encarga.", "Add what you have to do and the cat takes care of the rest.");
    if (block) { rect(ui.c, 12, 57, 4, 4, ACCENT); text_wrap(ui.c, state, 22, 55, APP_W - 34, INK, 2); }
    else text_wrap(ui.c, state, 12, 55, APP_W - 24, INK, 2);
    if (!M.s.apps && button(12, 80, 130, 20, T("Elegir apps", "Choose apps"), B_MAIN)) go(S_APPS);

    // the list, by day: today (and anything late) first, then the days ahead, then the days before
    static ViewRow rows[TASKS_MAX * 2];
    static bool filters_open;
    int hidden = 0;
    int k = task_view(&M, now, rows, TASKS_MAX * 2, &hidden);
    int top = M.s.apps ? 84 : 108;
    Canvas *c = ui.c;
    ui.scroll = 0;
    // what the filters show, and the button that opens them
    {
        char sum[160], a[64], bk[64];
        int av = M.s.view_ahead, bv = M.s.view_back;
        if (av == 0) snprintf(a, sizeof a, "%s", T("Hoy", "Today"));
        else if (av == VIEW_ALL) snprintf(a, sizeof a, "%s", T("Hoy y todo lo que viene", "Today and all ahead"));
        else if (av == 1) snprintf(a, sizeof a, "%s", T("Hoy y mañana", "Today and tomorrow"));
        else snprintf(a, sizeof a, T("Hoy y %d días más", "Today and %d more days"), av);
        if (M.s.view_hide_done) snprintf(bk, sizeof bk, "%s", T(", sin hechas", ", nothing done"));
        else if (bv == 0) snprintf(bk, sizeof bk, "%s", T(", hechas de hoy", ", done today"));
        else if (bv == 1) snprintf(bk, sizeof bk, "%s", T(", hechas desde ayer", ", done since yesterday"));
        else if (bv == VIEW_ALL) snprintf(bk, sizeof bk, "%s", T(", todo lo hecho", ", everything done"));
        else snprintf(bk, sizeof bk, T(", hechas en %d días", ", done in %d days"), bv);
        snprintf(sum, sizeof sum, "%s%s", a, bk);
        char tb[200];
        int bw = text_w(T("Filtros", "Filters")) + 26;
        text(c, text_fit(sum, APP_W - 30 - bw, tb, sizeof tb), 12, top + 4, MUTED);
        if (button(APP_W - 8 - bw, top, bw, 16, "", filters_open ? B_MAIN : B_PLAIN)) filters_open = !filters_open;
        u32 ink = filters_open ? CREAM : INK;
        int fx = APP_W - 8 - bw + 7, fy = top + 5;                 // a little funnel
        rect(c, fx, fy, 7, 1, ink); rect(c, fx + 1, fy + 2, 5, 1, ink); rect(c, fx + 2, fy + 4, 3, 1, ink); rect(c, fx + 3, fy + 5, 1, 2, ink);
        text(c, T("Filtros", "Filters"), fx + 11, top + 4, ink);
    }
    top += 20;
    int y = top + 4;
    static int list_scroll;
    int list_h = APP_H - 34 - top - (up_strip_shown() ? 26 : 0);
    int total = 0;
    for (int j = 0; j < k; j++) total += rows[j].task < 0 ? (j ? 18 : 14) : 30;
    if (hidden) total += 18;
    if (!filters_open && over_area(0, top, APP_W, list_h)) list_scroll -= ui.in->wheel;
    if (list_scroll > total - list_h) list_scroll = total - list_h;
    if (list_scroll < 0) list_scroll = 0;
    int empty_h = 0;     // the empty list's words, with the "more outside the filters" line under them
    if (!M.n) empty_h = text_wrap(c, T("Aún no tienes tareas. Las de Canvas llegan solas cuando conectes tu cuenta en Ajustes.", "No tasks yet. Canvas assignments arrive by themselves once you connect your account in Settings."), 12, y + 6, APP_W - 24, MUTED, 3) * (FONT_H + 3) + 4;
    else if (!k) empty_h = text_wrap(c, T("Nada que mostrar con estos filtros.", "Nothing to show with these filters."), 12, y + 6, APP_W - 24, MUTED, 3) * (FONT_H + 3) + 4;
    total += empty_h;
    int ry = y - list_scroll + empty_h;
    for (int j = 0; j < k; j++) {
        if (rows[j].task < 0) {                                       // a day's heading
            if (j) ry += 4;
            if (ry + 12 >= top && ry < top + list_h) {
                int key = rows[j].day;
                i64 at = time_of(key / 10000, key / 100 % 100, key % 100, 12, 0, 0);
                bool today = key == day_key(now);
                char dl[48];
                fmt_day(at, now, dl, sizeof dl);
                if (dl[0] >= 'a' && dl[0] <= 'z') dl[0] = (char)(dl[0] - 32);
                text(c, dl, 12, ry + 2, today ? INK : MUTED);
                int open_n = 0, all_n = 0;
                for (int z = j + 1; z < k && rows[z].task >= 0; z++) { all_n++; open_n += M.t[rows[z].task].state == ST_PENDING; }
                char cnt[48];
                if (open_n && open_n < all_n) snprintf(cnt, sizeof cnt, T("%d de %d pendientes", "%d of %d to do"), open_n, all_n);
                else if (open_n) snprintf(cnt, sizeof cnt, open_n == 1 ? T("1 pendiente", "1 to do") : T("%d pendientes", "%d to do"), open_n);
                else snprintf(cnt, sizeof cnt, all_n == 1 ? T("1 hecha", "1 done") : T("%d hechas", "%d done"), all_n);
                int tx = 12 + text_w(dl) + 6, cw = text_w(cnt);
                hline(c, tx, ry + 6, APP_W - 18 - cw - tx, SHADOW);
                text(c, cnt, APP_W - 12 - cw, ry + 2, MUTED);
            }
            ry += 14;
            continue;
        }
        Task *t = &M.t[rows[j].task];
        if (ry + 28 < top || ry > top + list_h) { ry += 30; continue; }
        bool over = !filters_open && ui.in->mx >= 8 && ui.in->mx < APP_W - 8 && ui.in->my >= ry && ui.in->my < ry + 27 && ui.in->my >= top && ui.in->my < top + list_h;
        bool counts = task_counts(&M, t, now);
        bool open = t->state == ST_PENDING;
        u32 bg = !open ? PAPER : over ? WHITE : CREAM;
        box(c, 8, ry, APP_W - 16, 27, bg, open ? INK : SHADOW);
        if (open) rect(c, 9, ry + 24, APP_W - 18, 2, SHADOW);          // the card's lip
        if (counts) { rect(c, 9, ry + 2, 3, 22, ACCENT); put(c, 9, ry + 1, ACCENT); }
        const SprSet *ic = icon_for(t);
        box(c, 15, ry + 3, 20, 20, open ? (counts ? VANILLA : PAPER) : 0, 0);  // a tile for the icon
        spr_draw(c, ic, 0, 25 - ic->w / 2, ry + 13 - ic->h / 2, false);
        char tb[200];
        text(c, text_fit(t->title[0] ? t->title : T("(sin título)", "(untitled)"), APP_W - 70, tb, sizeof tb), 41, ry + 4, open ? INK : MUTED);
        char when[64], sub[160];
        if (t->state == ST_DONE) snprintf(sub, sizeof sub, "%s", T("Listo", "Done"));
        else if (t->state == ST_GAVE_UP) snprintf(sub, sizeof sub, "%s", T("No se hizo", "Not done"));
        else if (t->kind == KIND_TIME) {
            if (t->timer_started) { int left = (int)(t->timer_started + t->minutes * 60 - now); snprintf(sub, sizeof sub, T("Timer: faltan %d:%02d", "Timer: %d:%02d left"), left / 60, left % 60); }
            else { fmt_day(t->due, now, when, sizeof when); snprintf(sub, sizeof sub, T("%d min de enfoque · %s", "%d min of focus · %s"), t->minutes, when); }
        } else {
            fmt_when(t->due, now, when, sizeof when);
            snprintf(sub, sizeof sub, "%s %s · %s", t->due < now ? T("Atrasada,", "Late,") : T("Entrega", "Due"), when, free_name(t->free));
        }
        if (t->state == ST_PENDING && !t->timer_started) {        // how it is planned
            const Block *bb = block_find(&M.s, t->block);
            char pl[96];
            if (bb) { snprintf(pl, sizeof pl, " · %s", block_title(bb)); strncat(sub, pl, sizeof sub - strlen(sub) - 1); }
            else if (t->plan_at && !counts) { fmt_when(t->plan_at, now, when, sizeof when); snprintf(pl, sizeof pl, T(" · la haces %s", " · doing it %s"), when); strncat(sub, pl, sizeof sub - strlen(sub) - 1); }
        }
        text(c, text_fit(sub, APP_W - 70, tb, sizeof tb), 41, ry + 14, t->due < now && t->state == ST_PENDING ? ACCENT : MUTED);
        if (over) ui.hand = true;
        if (over && ui.in->pressed) { open_task = t->id; go(S_TASK); }
        ry += 30;
    }
    if (hidden && ry < top + list_h) {
        char hb[96];
        snprintf(hb, sizeof hb, hidden == 1 ? T("1 tarea más fuera de los filtros", "1 more task outside the filters") : T("%d tareas más fuera de los filtros", "%d more tasks outside the filters"), hidden);
        text(c, hb, 12, ry + 6, MUTED);
    }
    // keep the list inside its box
    paper(c, top - 4, 4);
    hline(c, 8, top - 1, APP_W - 16, SHADOW);
    if (filters_open) {
        static const int days[] = { 0, 1, 7, 30, VIEW_ALL };
        const char *lab[] = { T("Hoy", "Today"), "1", "7", "30", T("Todo", "All") };
        int px = 8, py = top - 2, pw = APP_W - 16, ph = 104;
        bool inside = over_area(px, py, pw, ph) || over_area(APP_W - 80, top - 22, 72, 18);
        panel(px, py, pw, ph);
        int ia = 0, ib = 0;
        for (int i = 0; i < 5; i++) { if (days[i] == M.s.view_ahead) ia = i; if (days[i] == M.s.view_back) ib = i; }
        text(c, T("Pendientes: cuántos días adelante", "To do: how many days ahead"), px + 8, py + 7, INK);
        if (chips(px + 8, py + 19, lab, 5, &ia)) { M.s.view_ahead = days[ia]; changed(); }
        bool show = !M.s.view_hide_done;
        if (toggle(px + 8, py + 42, T("Mostrar las hechas", "Show what is done"), &show)) { M.s.view_hide_done = !show; changed(); }
        u32 col = show ? INK : MUTED;
        text(c, T("Hechas: cuántos días atrás", "Done: how many days back"), px + 8, py + 60, col);
        if (show && chips(px + 8, py + 72, lab, 5, &ib)) { M.s.view_back = days[ib]; changed(); }
        if (!show) { int x = px + 8; for (int i = 0; i < 5; i++) { int w = text_w(lab[i]) + 12; box(c, x, py + 72, w, 15, PAPER, SHADOW); text(c, lab[i], x + 6, py + 75, MUTED); x += w + 4; } }
        text(c, T("Lo que tapa ahora y lo atrasado siempre sale.", "What covers now and anything late always shows."), px + 8, py + 92, MUTED);
        if (ui.in->pressed && !inside) filters_open = false;
    }
    if (up_strip_shown()) { paper(c, top + list_h, APP_H - 34 - top - list_h); update_strip(APP_H - 34 - 24, block); }
    footer();
    if (button(8, APP_H - 27, 120, 20, T("+ Nueva tarea", "+ New task"), B_MAIN)) go(S_NEW);
    {   // friends: with its word when there is room, only the heart when the emergency exit is there
        const char *fl = T("Amigos", "Friends");
        int fw = block ? 22 : text_w(fl) + 30;
        if (button(134, APP_H - 27, fw, 20, "", B_PLAIN)) go(S_FRIENDS);
        const SprSet *h = spr_icon(IC_CORAZON);
        spr_draw(ui.c, h, 0, 134 + (block ? (22 - h->w) / 2 : 8), APP_H - 17 - h->h / 2, false);
        if (!block) text(ui.c, fl, 134 + 12 + h->w, APP_H - 21, INK);
    }
    if (block && link_text(APP_W - 10 - text_w(T("Salida de emergencia", "Emergency exit")), APP_H - 20, T("Salida de emergencia", "Emergency exit"))) { exit_then_quit = false; go(S_EXIT); }
}

// The emergency exit and giving up on a task that counts ask for the same wait.
#define WAIT_SECS 60
static int wait_left(uint32_t since) { return WAIT_SECS - (int)((plat_ticks() - since) / 1000); }
static void wait_words(int y, int w, int left) {
    char b[80];
    snprintf(b, sizeof b, T("Espera %d segundos...", "Wait %d seconds..."), left);
    label(12, y, b, MUTED);
    wrap(12, y + 14, w, T("Si sales de esta pantalla, la cuenta empieza otra vez.", "If you leave this screen, the count starts over."), MUTED, 2);
}

static void task_screen(i64 now) {
    Task *t = task_find(&M, open_task);
    if (!t) { go(S_HOME); return; }
    title_bar(t->kind == KIND_TIME ? T("Bloque de enfoque", "Focus block") : T("Entrega", "Delivery"));
    char b[400], w[64];
    int y = 40;
    y += wrap(12, y, APP_W - 24, t->title, INK, 3) + 2;
    if (t->kind == KIND_TIME) { fmt_day(t->due, now, w, sizeof w); snprintf(b, sizeof b, T("%d minutos · %s", "%d minutes · %s"), t->minutes, w); }
    else { fmt_when(t->due, now, w, sizeof w); snprintf(b, sizeof b, T("Se entrega %s · te liberas con %s", "Due %s · you get free with %s"), w, free_name(t->free)); }
    y += wrap(12, y, APP_W - 24, b, MUTED, 2) + 4;
    if (t->state == ST_PENDING) {
        char pw[200]; plan_words(t, now, pw, sizeof pw);
        const char *lab = t->plan_at || block_find(&M.s, t->block) ? T("Cambiar", "Change") : T("Planear", "Plan");
        bool can = !task_counts(&M, t, now);
        int h = wrap(12, y, can ? APP_W - 34 - text_w(lab) : APP_W - 24, pw, MUTED, 2);
        if (can && link_text(APP_W - 12 - text_w(lab), y, lab)) { go(S_PLAN); return; }
        y += h + 6;
    } else y += 4;
    const Repeat *rule = repeat_find(&M, t->repeat);
    if (rule) {
        const char *lab = T("Ver", "See");
        days_words(rule->days, w, sizeof w); snprintf(b, sizeof b, T("Se repite: %s.", "Repeats: %s."), w);
        int h = wrap(12, y, APP_W - 34 - text_w(lab), b, MUTED, 2);
        if (link_text(APP_W - 12 - text_w(lab), y, lab)) { rep_back = S_TASK; go(S_REPEATS); return; }
        y += h + 6;
    }
    {
        bool late = t->state == ST_PENDING && t->kind == KIND_DELIVER && t->due < now;
        corner_cat(t->state == ST_DONE ? EMO_CONTENTO : t->timer_started ? EMO_SUENO : late ? EMO_MOLESTO : EMO_NEUTRAL);
    }
    if (t->state == ST_DONE) {
        static const char *how_es[] = { "", "Terminó el timer.", "Guardaste el archivo.", "Canvas la marcó entregada.", "Hiciste el commit.", "Tu testigo te dio el código.", "Tu testigo no contestó a tiempo, así que el gato te dejó ir.", "Listo." };
        static const char *how_en[] = { "", "The timer ran out.", "You saved the file.", "Canvas marked it handed in.", "You made the commit.", "Your witness gave you the code.", "Your witness did not answer in time, so the cat let you go.", "Done." };
        draw_icon(spr_icon(IC_LISTO), 12, y);
        wrap(30, y + 1, APP_W - 42, es() ? how_es[t->how] : how_en[t->how], GOOD, 3);
        return;
    }
    if (t->state == ST_GAVE_UP) { wrap(12, y, APP_W - 24, T("Este no se hizo.", "This one did not get done."), MUTED, 2); return; }

    switch (t->free) {
    case FREE_TIMER:
        if (!t->timer_started) {
            y += wrap(12, y, APP_W - 24, T("Cuando empieces, el gato sigue echado hasta que termine el tiempo. Luego se va solo.", "Once you start, the cat stays until the time is up. Then it leaves by itself."), INK, 3) + 6;
            snprintf(b, sizeof b, T("Empezar (%d min)", "Start (%d min)"), t->minutes);
            if (button(12, y, 140, 20, b, B_MAIN)) { t->timer_started = now; changed(); }
        } else {
            int left = (int)(t->timer_started + t->minutes * 60 - now); if (left < 0) left = 0;
            snprintf(b, sizeof b, "%d:%02d", left / 60, left % 60);
            draw_icon(spr_icon(IC_TIMER), 12, y);
            text(ui.c, b, 32, y + 3 - ui.scroll, INK);
            y += 20;
            y += wrap(12, y, APP_W - 24, T("Sigue así. El gato se va cuando llegue a cero.", "Keep going. The cat leaves when it reaches zero."), MUTED, 2) + 6;
            if (button(12, y, 110, 18, T("Volver a empezar", "Start over"), B_PLAIN)) { t->timer_started = 0; changed(); }
        }
        break;
    case FREE_FILE: case FREE_COMMIT: {
        y += wrap(12, y, APP_W - 24, t->free == FREE_FILE ? T("Guarda este archivo con algo dentro y el gato se va solo:", "Save this file with something in it and the cat leaves by itself:")
                                                           : T("Haz un commit en esta carpeta y el gato se va solo:", "Make a commit in this folder and the cat leaves by itself:"), INK, 3) + 2;
        y += wrap(12, y, APP_W - 24, t->path, MUTED, 3) + 8;
        if (button(12, y, 110, 18, T("Revisar ahora", "Check now"), B_PLAIN)) {
            if (check_local(t, now)) changed();
            else say(t->free == FREE_FILE ? T("Todavía no aparece guardado después de crear la tarea.", "It has not been saved since you made the task.")
                                          : T("Todavía no hay un commit nuevo ahí.", "There is no new commit there yet."));
        }
        break;
    }
    case FREE_CANVAS: {
        if (!canvas_ready()) {
            y += wrap(12, y, APP_W - 24, T("Conecta tu Canvas en Ajustes para que Not Meow pueda revisar esta entrega.", "Connect your Canvas in Settings so Not Meow can check this one."), INK, 3) + 6;
            if (button(12, y, 110, 18, T("Ir a Ajustes", "Go to Settings"), B_PLAIN)) go(S_SETTINGS);
            break;
        }
        y += wrap(12, y, APP_W - 24, T("Cuando la entregues en Canvas, el gato se va solo. Not Meow revisa cada pocos minutos.", "Once you hand it in on Canvas, the cat leaves by itself. Not Meow checks every few minutes."), INK, 3) + 4;
        Seen *s = seen_of(t->id);
        if (s) {
            int ago = (int)((now - s->at) / 60);
            char a2[64]; if (ago < 1) str_copy(a2, T("hace un momento", "just now"), sizeof a2); else snprintf(a2, sizeof a2, T("hace %d min", "%d min ago"), ago);
            snprintf(b, sizeof b, "%s (%s)", cv_words(s->cv), a2);
            y += wrap(12, y, APP_W - 24, b, s->cv == CV_NOT_YET ? MUTED : ACCENT, 3) + 4;
        }
        bool busy = (job.type == JOB_SUB || job.type == JOB_LOOKUP) && job.task == t->id;
        if (button(12, y, 130, 18, busy ? T("Revisando...", "Checking...") : T("Ya la entregué", "I handed it in"), B_MAIN) && !busy)
            enqueue(t->canvas_assignment ? JOB_SUB : JOB_LOOKUP, t->id);
        if (t->canvas_assignment && button(150, y, 110, 18, T("Abrir en Canvas", "Open in Canvas"), B_PLAIN)) {
            char u[600]; snprintf(u, sizeof u, "%s/courses/%lld/assignments/%lld", canvas_base_url, (long long)t->canvas_course, (long long)t->canvas_assignment);
            plat_open_url(u);
        }
        break;
    }
    case FREE_WITNESS: {
        const char *who = t->witness < M.s.witnesses ? M.s.witness[t->witness].name : "?";
        if (!t->witness_asked) {
            snprintf(b, sizeof b, T("Cuando acabes, pídele a %s el código de 6 dígitos de su app. Si no contesta en %d min, el gato te deja ir.", "When you finish, ask %s for the 6-digit code in their app. If they do not answer in %d min, the cat lets you go."), who, t->witness_wait);
            y += wrap(12, y, APP_W - 24, b, INK, 4) + 6;
            str_copy(b, T("Ya le pedí el código", "I asked for the code"), sizeof b);
            if (button(12, y, 150, 18, b, B_MAIN)) { t->witness_asked = now; changed(); }
        } else {
            When wh = when_of(t->witness_asked + t->witness_wait * 60); char clk[8]; fmt_clock(wh.h * 60 + wh.mi, clk);
            snprintf(b, sizeof b, T("Escribe el código que te dé %s. Si no contesta, el gato te deja ir a las %s.", "Type the code %s gives you. If they do not answer, the cat lets you go at %s."), who, clk);
            y += wrap(12, y, APP_W - 24, b, INK, 3) + 4;
            bool enter = field(1, 12, y, 90, code_in, sizeof code_in, "123 456", false);
            if (button(110, y, 80, 16, T("Comprobar", "Check"), B_MAIN) || enter) {
                if (t->witness < M.s.witnesses && totp_check(M.s.witness[t->witness].secret, code_in, now)) { task_finish(&M, t, HOW_WITNESS, now); changed(); }
                else { say(T("Ese código no es. Pídele uno nuevo.", "That is not the code. Ask for a new one.")); code_in[0] = 0; }
            }
        }
        break;
    }
    }
    // giving up on a task
    int by = APP_H - 30;
    bool fresh = !t->by_rule && now - t->created < 600;
    if (confirm_delete == t->id && !fresh && task_counts(&M, t, now)) {
        int left = wait_left(give_since);
        if (left > 0) { wait_words(APP_H - 50, 200, left); return; }   // the cat sits to its right
    }
    const char *lab = confirm_delete == t->id ? (fresh ? T("Toca otra vez para borrar", "Tap again to delete") : T("Toca otra vez: cuenta como no hecha", "Tap again: counts as not done"))
                                              : (fresh ? T("Borrar tarea", "Delete task") : T("Rendirme con esta", "Give up on this one"));
    if (confirm_delete == t->id ? button(12, by, 200, 18, lab, B_DANGER) : link_text(12, by + 5, lab)) {
        if (confirm_delete != t->id) { confirm_delete = t->id; give_since = plat_ticks(); }
        else { if (fresh) task_remove(&M, t->id); else task_give_up(&M, t, now); changed(); go(S_HOME); }
    }
}

static i64 nt_due(i64 now) {
    i64 base = day_start_of(now) + (i64)nt.day * 86400 + 43200;     // noon of that day, safe from DST
    When w = when_of(base);
    int mins = parse_hhmm(nt.clock); if (mins < 0) mins = 23 * 60 + 59;
    if (mins >= 1440) mins = 1439;
    return time_of(w.y, w.mo, w.d, mins / 60, mins % 60, 0);
}
// A task that repeats: the rule, and today's task when today is one of its days.
static const char *repeat_save(const Task *plan, i64 now) {
    if (M.n >= TASKS_MAX) return T("Ya tienes demasiadas tareas.", "You have too many tasks.");
    Repeat r; memset(&r, 0, sizeof r);
    str_copy(r.title, nt.title, sizeof r.title);
    r.kind = nt.kind; r.free = nt.kind == KIND_TIME ? FREE_TIMER : nt.free; r.minutes = nt.minutes;
    int due = parse_hhmm(nt.clock), at = parse_hhmm(np.clock);
    r.due = due < 0 || due > 1439 ? 1439 : due;
    if (nt.kind == KIND_DELIVER && nt.free != FREE_WITNESS) str_copy(r.path, nt.path, sizeof r.path);
    r.witness = nt.witness; r.witness_wait = nt.wait;
    r.plan = !plan->plan_at ? -1 : at > 1439 ? 1439 : at; r.block = plan->block;
    r.days = nt_days;
    Repeat *k = repeat_add(&M, &r);
    if (!k) return T("Ya tienes demasiadas tareas que se repiten.", "You have too many repeating tasks.");
    Task *t = repeat_make(&M, k, now);
    if (t) { t->by_rule = false; say(T("Listo, se repite. La primera es hoy.", "Done, it repeats. The first one is today.")); }
    else {
        char d[48], b[160]; fmt_day(repeat_next(k, now), now, d, sizeof d);
        snprintf(b, sizeof b, T("Listo, se repite. La primera llega %s.", "Done, it repeats. The first one arrives %s."), d); say(b);
    }
    return 0;
}
// "It repeats", or why it cannot.
static void repeat_toggle(int y, bool can) {
    if (can) toggle(12, y, T("Se repite cada semana", "Repeats every week"), &nt_repeat);
    else label(12, y + 1, nt.source[0] ? T("Viene del calendario: no se repite.", "It comes from the calendar: it does not repeat.")
                                       : T("Las de Canvas llegan solas: no se repiten.", "Canvas ones arrive by themselves: they do not repeat."), MUTED);
}
enum { P_FILE = 1, P_REPO, P_APP };
static void new_screen(i64 now) {
    title_bar(T("Nueva tarea", "New task"));
    int y = 40;
    label(12, y, T("Qué tienes que hacer", "What you have to do"), MUTED); y += 12;
    field(10, 12, y, APP_W - 24, nt.title, sizeof nt.title, T("Ensayo de historia", "History essay"), false); y += 22;
    const char *kinds[] = { T("Bloque de tiempo", "Time block"), T("Entrega", "Delivery") };
    int kind = nt.kind == KIND_TIME ? 0 : 1;
    if (chips(12, y, kinds, 2, &kind)) nt.kind = kind ? KIND_DELIVER : KIND_TIME;
    if (M.s.ical_url[0] && link_text(APP_W - 12 - text_w(T("Del calendario", "From calendar")), y + 3, T("Del calendario", "From calendar"))) { go(S_CAL); return; }
    y += 22;
    char b[160];
    bool can = !nt.source[0] && (nt.kind == KIND_TIME || nt.free != FREE_CANVAS), rep = can && nt_repeat;
    if (nt.kind == KIND_TIME) {
        label(12, y, T("Cuánto tiempo", "How long"), MUTED); if (!rep) label(160, y, T("Qué día", "Which day"), MUTED); y += 12;
        snprintf(b, sizeof b, "%d min", nt.minutes);
        stepper(12, y, 130, b, &nt.minutes, 5, 240, 5);
        const char *days[] = { T("Hoy", "Today"), T("Mañana", "Tomorrow") };
        int d = nt.day > 1 ? 1 : nt.day; if (!rep) chips(160, y, days, 2, &d);
        nt.day = d;
        y += 24;
        repeat_toggle(y, can); y += 18;
        if (rep) { day_buttons(12, y, 30, 34, &nt_days); y += 22; }
        wrap(12, y, APP_W - 24, T("Te liberas con el timer: cuando termines los minutos, el gato se va.", "You get free with the timer: once the minutes are up, the cat leaves."), MUTED, 3);
    } else {
        label(12, y, rep ? T("Días de entrega", "Due days") : T("Día de entrega", "Due day"), MUTED); label(190, y, T("Hora", "Time"), MUTED); y += 12;
        char d[48]; fmt_day(day_start_of(now) + (i64)nt.day * 86400 + 43200, now, d, sizeof d);
        if (rep) day_buttons(12, y, 23, 24, &nt_days); else stepper(12, y, 170, d, &nt.day, 0, 120, 1);
        field(11, 190, y, 60, nt.clock, sizeof nt.clock, "23:59", false);
        y += 21;
        repeat_toggle(y, can); y += 17;
        label(12, y, T("Cómo te liberas", "How you get free"), MUTED); y += 12;
        const char *frees[] = { T("Archivo", "File"), "Canvas", "Commit", T("Testigo", "Witness") };
        int f = nt.free - 1; if (f < 0) f = 0;
        if (chips(12, y, frees, 4, &f)) nt.path[0] = 0;
        nt.free = f + 1;
        y += 22;
        if (nt.free == FREE_FILE || nt.free == FREE_COMMIT) {
            char pb[300];
            text(ui.c, nt.path[0] ? text_fit(nt.path, APP_W - 110, pb, sizeof pb) : (nt.free == FREE_FILE ? T("Ningún archivo todavía", "No file yet") : T("Ninguna carpeta todavía", "No folder yet")), 12, y + 5 - ui.scroll, nt.path[0] ? INK : MUTED);
            if (button(APP_W - 92, y, 80, 16, T("Elegir...", "Choose..."), B_PLAIN)) plat_choose_path(nt.free == FREE_FILE ? P_FILE : P_REPO, nt.free == FREE_COMMIT);
            y += 22;
            wrap(12, y, APP_W - 24, nt.free == FREE_FILE ? T("Elige el archivo en el que vas a trabajar. Cuenta en cuanto lo guardes después de crear esta tarea.", "Pick the file you will work on. It counts once you save it after making this task.")
                                                         : T("La carpeta del repositorio. Cuenta cualquier commit nuevo.", "The repository folder. Any new commit counts."), MUTED, 3);
        } else if (nt.free == FREE_CANVAS) {
            field(12, 12, y, APP_W - 24, nt.link, sizeof nt.link, T("Pega el enlace de la tarea en Canvas", "Paste the assignment link from Canvas"), false);
            y += 22;
            wrap(12, y, APP_W - 24, canvas_ready() ? T("Las tareas de tus cursos ya llegan solas; usa esto solo si falta alguna.", "Your course assignments already arrive by themselves; use this only if one is missing.")
                                                   : T("Primero conecta tu Canvas en Ajustes.", "First connect your Canvas in Settings."), MUTED, 3);
        } else {
            if (!M.s.witnesses) {
                wrap(12, y, APP_W - 24, T("Todavía no tienes testigos. Agrega uno en Ajustes: alguien que te dé un código cuando acabes.", "You have no witnesses yet. Add one in Settings: someone who gives you a code when you finish."), MUTED, 3);
                if (button(12, y + 40, 110, 18, T("Ir a Ajustes", "Go to Settings"), B_PLAIN)) go(S_SETTINGS);
            } else {
                if (nt.witness >= M.s.witnesses) nt.witness = 0;
                stepper(12, y, 170, M.s.witness[nt.witness].name, &nt.witness, 0, M.s.witnesses - 1, 1);
                y += 22;
                label(12, y, T("Si no contesta, el gato te deja ir tras", "If they do not answer, the cat lets you go after"), MUTED); y += 12;
                snprintf(b, sizeof b, "%d min", nt.wait);
                stepper(12, y, 130, b, &nt.wait, 10, 180, 10);
            }
        }
    }
    plan_widget(APP_H - 126, &np, now, nt.kind, rep ? 0 : nt.kind == KIND_TIME ? nt.day : -1);
    if (screen != S_NEW) return;
    if (button(12, APP_H - 30, 120, 20, T("Guardar", "Save"), B_MAIN)) {
        const char *err = 0;
        i64 c = 0, item = 0; int lk = CL_NONE;
        Task probe; memset(&probe, 0, sizeof probe);
        int day = nt.day; if (rep) nt.day = 0;     // the hours are compared on the same day
        probe.kind = nt.kind; probe.due = nt.kind == KIND_TIME ? day_start_of(now) + (i64)nt.day * 86400 + 43200 : nt_due(now);
        nt.day = day;
        if (!nt.title[0]) err = T("Ponle un nombre.", "Give it a name.");
        else if (nt.kind == KIND_DELIVER && parse_hhmm(nt.clock) < 0) err = T("La hora no se entiende. Usa algo como 23:59.", "That time is not valid. Use something like 23:59.");
        else if (nt.kind == KIND_DELIVER && (nt.free == FREE_FILE || nt.free == FREE_COMMIT) && !nt.path[0]) err = nt.free == FREE_FILE ? T("Elige el archivo.", "Choose the file.") : T("Elige la carpeta.", "Choose the folder.");
        else if (nt.kind == KIND_DELIVER && nt.free == FREE_CANVAS && (lk = canvas_parse_link(nt.link, &c, &item)) == CL_NONE) err = T("Ese enlace no es de una tarea de Canvas.", "That link is not a Canvas assignment.");
        else if (nt.kind == KIND_DELIVER && nt.free == FREE_WITNESS && !M.s.witnesses) err = T("Agrega un testigo primero.", "Add a witness first.");
        else if (rep && !nt_days) err = T("Elige al menos un día.", "Pick at least one day.");
        else if (!rep && nt.kind == KIND_DELIVER && nt_due(now) < now) err = T("Esa hora ya pasó.", "That time has already passed.");
        else err = plan_apply(&probe, &np, now);
        if (!err && rep && !(err = repeat_save(&probe, now))) { changed(); go(S_HOME); return; }
        if (err) say(err);
        else {
            Task *t = task_add(&M);
            if (!t) { say(T("Ya tienes demasiadas tareas.", "You have too many tasks.")); return; }
            str_copy(t->title, nt.title, sizeof t->title);
            t->kind = nt.kind; t->created = now;
            t->plan_at = probe.plan_at; t->block = probe.block;
            if (nt.kind == KIND_TIME) { t->free = FREE_TIMER; t->minutes = nt.minutes; t->due = day_start_of(now) + (i64)nt.day * 86400 + 43200; }
            else {
                t->free = nt.free; t->due = nt_due(now);
                str_copy(t->path, nt.path, sizeof t->path);
                t->witness = nt.witness; t->witness_wait = nt.wait;
                if (nt.source[0]) str_copy(t->source, nt.source, sizeof t->source);   // from the calendar
                if (nt.free == FREE_CANVAS) {
                    t->canvas_course = c;
                    if (lk == CL_ASSIGNMENT) t->canvas_assignment = item;
                    else { str_copy(t->path, nt.link, sizeof t->path); enqueue(JOB_LOOKUP, t->id); }
                    snprintf(t->source, sizeof t->source, "canvas:%lld:%lld", (long long)c, (long long)(lk == CL_ASSIGNMENT ? item : -item));
                    if (lk == CL_ASSIGNMENT) enqueue(JOB_SUB, t->id);
                }
            }
            changed(); go(S_HOME);
        }
    }
}

static void cal_screen(i64 now) {
    title_bar(T("Del calendario", "From calendar"));
    int y = 40;
    if (ncal < 0) { wrap(12, y, APP_W - 24, ical_msg[0] ? ical_msg : T("Leyendo tu calendario...", "Reading your calendar..."), MUTED, 4); return; }
    if (!ncal) { wrap(12, y, APP_W - 24, T("No hay nada en las próximas dos semanas.", "Nothing in the next two weeks."), MUTED, 3); return; }
    if (over_area(0, 36, APP_W, APP_H - 36)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > ncal * 26 - (APP_H - 80)) ui.scroll = ncal * 26 - (APP_H - 80);
    if (ui.scroll < 0) ui.scroll = 0;
    y += wrap(12, y, APP_W - 24, T("Elige uno para hacerlo tarea:", "Pick one to make it a task:"), MUTED, 2);
    for (int i = 0; i < ncal; i++) {
        char w[64], b[200], tb[200];
        fmt_when(cal[i].start, now, w, sizeof w);
        if (cal[i].allday) { char *sp = strrchr(w, ' '); if (sp) *sp = 0; }
        snprintf(b, sizeof b, "%s", cal[i].title);
        int ry = y + i * 26;
        if (ry - ui.scroll < 36) continue;
        char src[96]; snprintf(src, sizeof src, "ical:%.80s@%d", cal[i].uid, day_key(cal[i].start));
        bool made = task_by_source(&M, src) != 0;      // already one of the tasks: shown, not picked twice
        bool over = !made && hit(8, ry, APP_W - 16, 24);
        if (over) ui.hand = true;
        rect(ui.c, 9, ry + 1 - ui.scroll, APP_W - 18, 22, over ? WHITE : made ? PAPER : CREAM);
        frame(ui.c, 8, ry - ui.scroll, APP_W - 16, 24, made ? MUTED : INK);
        text(ui.c, text_fit(b, APP_W - 30, tb, sizeof tb), 14, ry + 3 - ui.scroll, made ? MUTED : INK);
        if (made) { char m2[120]; snprintf(m2, sizeof m2, T("%s · ya es tarea", "%s · already a task"), w); text(ui.c, m2, 14, ry + 13 - ui.scroll, MUTED); }
        else text(ui.c, w, 14, ry + 13 - ui.scroll, MUTED);
        if (over && ui.in->pressed) {
            go(S_NEW);
            str_copy(nt.source, src, sizeof nt.source);
            str_copy(nt.title, cal[i].title, sizeof nt.title);
            i64 due = ical_due(&cal[i]);
            nt.day = days_apart(now, due);
            if (nt.day < 0) nt.day = 0;
            When wd = when_of(due); fmt_clock(wd.h * 60 + wd.mi, nt.clock);
            return;
        }
    }
    int s = ui.scroll; ui.scroll = 0; paper(ui.c, 0, 38); title_bar(T("Del calendario", "From calendar")); ui.scroll = s;
}

// ---- the browser extension's page ---------------------------------------------------------
// The page with the extension's downloads and steps, opened at the part for your browser.
#define EXT_PAGE "https://notmeow.daniui.dev/extension"
static const char *browser_name(const char *b) {
    static const char *k[] = { "chrome", "edge", "brave", "firefox", "opera", "vivaldi", "arc", "safari" };
    static const char *n[] = { "Chrome", "Edge", "Brave", "Firefox", "Opera", "Vivaldi", "Arc", "Safari" };
    for (int i = 0; i < 8; i++) if (!strcmp(b, k[i])) return n[i];
    return 0;
}
static void open_extension_page(void) {
    const char *b = plat_browser();
    char url[160];
    // Opera, Vivaldi and Arc take Chrome's extension the same way Chrome does
    const char *part = !strcmp(b, "opera") || !strcmp(b, "vivaldi") || !strcmp(b, "arc") ? "chrome" : b;
    if (browser_name(b)) snprintf(url, sizeof url, "%s#%s", EXT_PAGE, part); else snprintf(url, sizeof url, "%s", EXT_PAGE);
    plat_open_url(url);
}
// The button, and under it which browser the page will open for. Returns the height used.
static int extension_button(int y) {
    const char *lab = T("Tapar también sitios web", "Cover websites too");
    int w = text_w(lab) + 20;
    if (button(12, y, w, 18, lab, B_PLAIN)) open_extension_page();
    const char *name = browser_name(plat_browser());
    if (!name) return 22;
    char b[120];
    if (!strcmp(plat_browser(), "safari")) snprintf(b, sizeof b, "%s", T("Safari todavía no: usa Chrome, Edge, Brave o Firefox.", "Not in Safari yet: use Chrome, Edge, Brave or Firefox."));
    else snprintf(b, sizeof b, T("Te lleva a los pasos para %s.", "Takes you to the steps for %s."), name);
    text(ui.c, b, 12, y + 22 - ui.scroll, MUTED);
    return 36;
}

static void settings_screen(i64 now) {
    bool locked = should_block(&M, now);
    if (over_area(0, 32, APP_W, APP_H - 32)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > content_h - APP_H + 20) ui.scroll = content_h - APP_H + 20;
    if (ui.scroll < 0) ui.scroll = 0;
    int y = 40;
    char b[300];
    // the cat
    label(12, y, T("Tu gato", "Your cat"), MUTED); y += 12;
    static const int order[] = { WHO_MISIFUS, WHO_TRIKI, WHO_DAMI, WHO_HIGGS, WHO_MOLLY, WHO_FELIX, WHO_PULGA, WHO_PANPAN, WHO_BISCUIT, WHO_LUNA };
    static const char *names[] = { "Misifus", "Triki", "Dami", "Luna", "Higgs", "Molly", "Felix", "Pulga", "Pan-Pan", "Biscuit" };
    _Static_assert(sizeof names / sizeof *names == WHO_N, "a name for every cat");
    int cats = M.s.luna ? 10 : 9;
    for (int i = 0; i < cats; i++) {   // rows of six: the cell and its name under it
        int who = order[i], x = 12 + (i % 6) * 46, cy = y + (i / 6) * 64;
        const SprSet *s = spr_sit(who, who == M.s.who ? EMO_CONTENTO : EMO_NEUTRAL);
        if (who == M.s.who) { rect(ui.c, x, cy - ui.scroll, 44, 44, CREAM); frame(ui.c, x, cy - ui.scroll, 44, 44, ACCENT); }
        spr_draw_dressed(ui.c, s, 0, x + (44 - s->w) / 2, cy + 42 - s->h - ui.scroll, false, who == M.s.who ? worn_acc(&M.s) : -1);
        if (hit(x, cy, 44, 44)) { ui.hand = true; if (ui.in->pressed) { M.s.who = who; changed(); } }
        label(x + (44 - text_w(names[who])) / 2, cy + 48, names[who], who == M.s.who ? INK : MUTED);
    }
    y += ((cats + 5) / 6) * 64 + 2;
    // hours
    label(12, y, T("Horario de oficina", "Office hours"), MUTED); y += 12;
    const char *from = T("de", "from"), *to = T("a", "to");
    int fx = 12 + text_w(from) + 6, tx = fx + 62 + 6, ex = tx + text_w(to) + 6;
    label(12, y + 4, from, INK);
    if (!locked) {
        field(20, fx, y, 62, f_start, sizeof f_start, "8:00", false);
        label(tx, y + 4, to, INK);
        field(21, ex, y, 62, f_end, sizeof f_end, "21:30", false);
        int a = parse_hhmm(f_start), z = parse_hhmm(f_end);
        if (a >= 0 && z >= 0 && (a != M.s.day_start || z != M.s.day_end)) { M.s.day_start = a; M.s.day_end = z >= 1440 ? 1439 : z; changed(); }
    } else { char s1[8], s2[8]; fmt_clock(M.s.day_start, s1); fmt_clock(M.s.day_end, s2); snprintf(b, sizeof b, T("%s a %s", "%s to %s"), s1, s2); label(fx, y + 4, b, INK); }
    y += 22;
    label(12, y, T("Lo que no planees empieza a tapar", "What you do not plan starts covering"), MUTED); y += 12;
    snprintf(b, sizeof b, T("%d horas antes", "%d hours before"), M.s.net_hours);
    int nh = M.s.net_hours;
    if (stepper(12, y, 170, b, &nh, locked ? M.s.net_hours : 2, 72, 2)) { M.s.net_hours = nh; changed(); }
    y += 24;
    label(12, y, T("Avisar antes de que llegue el gato", "Tell me before the cat comes"), MUTED); y += 12;
    static const int mins[] = { 0, 5, 10 };
    const char *ahead[] = { "No", "5 min", "10 min" };
    int na = M.s.notice_min == 10 ? 2 : M.s.notice_min ? 1 : 0;
    if (chips(12, y, ahead, 3, &na)) { M.s.notice_min = mins[na]; changed(); }
    y += 24;
    // work blocks
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Bloques de trabajo", "Work blocks"), MUTED); y += 14;
    if (!M.s.blocks) y += wrap(12, y, APP_W - 24, T("Un rato para varias tareas, con descansos de por medio. El gato tapa en los turnos de trabajo y te deja libre en los descansos.", "A stretch of time for several tasks, with breaks in between. The cat covers in the work turns and leaves you alone in the breaks."), INK, 4) + 4;
    for (int i = 0; i < M.s.blocks; i++) {
        const Block *bk = &M.s.block[i];
        char tb[200];
        label(16, y, text_fit(block_title(bk), APP_W - 80, tb, sizeof tb), INK);
        if (link_text(APP_W - 12 - text_w(T("Editar", "Edit")), y, T("Editar", "Edit"))) { block_load(bk->id, S_SETTINGS); go(S_BLOCK); return; }
        y += 12;
        block_words(bk, now, b, sizeof b);
        y += wrap(16, y, APP_W - 28, b, MUTED, 2) + 4;
    }
    if (M.s.blocks < BLOCKS_MAX && button(12, y, 110, 18, T("Nuevo bloque", "New block"), B_PLAIN)) { block_load(0, S_SETTINGS); go(S_BLOCK); return; }
    y += 28;
    // tasks that repeat
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Tareas que se repiten", "Repeating tasks"), MUTED); y += 14;
    if (!M.repeats) y += wrap(12, y, APP_W - 24, T("Al crear una tarea puedes hacer que se repita los días que elijas.", "When you make a task you can have it repeat on the days you pick."), INK, 3) + 10;
    else {
        enum { SHOW = 3 };
        for (int i = 0; i < M.repeats && i < SHOW; i++) {
            char tb[200], dw[96]; days_words(M.repeat[i].days, dw, sizeof dw);
            if (dw[0] >= 'a' && dw[0] <= 'z') dw[0] = (char)(dw[0] - 32);
            label(16, y, text_fit(M.repeat[i].title, APP_W - 28, tb, sizeof tb), INK); y += 12;
            label(16, y, dw, MUTED); y += 16;
        }
        if (M.repeats > SHOW) { snprintf(b, sizeof b, T("y %d más", "and %d more"), M.repeats - SHOW); label(16, y, b, MUTED); y += 14; }
        if (button(12, y, 150, 18, T("Ver o dejar de repetir", "See or stop repeating"), B_PLAIN)) { rep_back = S_SETTINGS; go(S_REPEATS); return; }
        y += 28;
    }
    if (locked) { y += wrap(12, y, APP_W - 24, T("Mientras el gato está echado no puedes quitar apps, testigos ni acortar el horario de oficina.", "While the cat is lying down you cannot remove apps or witnesses or shorten office hours."), ACCENT, 3) + 4; }
    // apps
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Apps que tapa el gato", "Apps the cat covers"), MUTED); y += 14;
    if (!M.s.apps) { label(12, y, T("Ninguna todavía.", "None yet."), INK); y += 14; }
    for (int i = 0; i < M.s.apps; i++) {
        label(16, y, M.s.app[i].name[0] ? M.s.app[i].name : M.s.app[i].id, INK);
        if (!locked && link_text(APP_W - 52, y, T("Quitar", "Remove"))) { memmove(&M.s.app[i], &M.s.app[i + 1], sizeof(AppRef) * (size_t)(M.s.apps - i - 1)); M.s.apps--; changed(); i--; }
        y += 14;
    }
    if (button(12, y, 110, 18, T("Agregar apps", "Add apps"), B_PLAIN)) go(S_APPS);
    y += 28;
    // websites
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Páginas que tapa el gato", "Websites the cat covers"), MUTED); y += 14;
    bool ext = extension_seen(now);
    y += wrap(12, y, APP_W - 24, ext ? T("La extensión de tu navegador está conectada. Las páginas se eligen en ella.", "Your browser extension is connected. Pick the websites in it.")
                                     : T("Instala la extensión de Not Meow en Chrome, Edge, Brave o Firefox y elige ahí qué páginas tapa.", "Install the Not Meow extension in Chrome, Edge, Brave or Firefox and pick there which websites it covers."), ext ? GOOD : INK, 3) + 4;
    y += extension_button(y) + 6;
    // canvas
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, "Canvas", MUTED); y += 12;
    field(30, 12, y, APP_W - 24, M.s.canvas_url, sizeof M.s.canvas_url, T("Dirección de Canvas de tu escuela", "Your school's Canvas address"), false); y += 20;
    field(31, 12, y, APP_W - 24, M.s.canvas_token, sizeof M.s.canvas_token, T("Token de acceso", "Access token"), true); y += 20;
    if (button(12, y, 70, 16, T("Probar", "Test"), B_PLAIN)) {
        changed();
        if (!canvas_ready()) str_copy(canvas_msg, T("Pon la dirección de tu Canvas y el token.", "Fill in your Canvas address and the token."), sizeof canvas_msg);
        else { str_copy(canvas_msg, T("Probando...", "Testing..."), sizeof canvas_msg); enqueue(JOB_SELF, 0); }
    }
    if (toggle(92, y + 3, T("Traer mis tareas solas", "Bring my assignments in"), &M.s.canvas_import)) { changed(); if (M.s.canvas_import) enqueue(JOB_PLANNER, 0); }
    y += 20;
    if (canvas_msg[0]) y += wrap(12, y, APP_W - 24, canvas_msg, canvas_ok ? GOOD : ACCENT, 3) + 2;
    y += wrap(12, y, APP_W - 24, T("El token se saca en Canvas: Cuenta, Configuración, Nuevo token de acceso. Solo se guarda en esta computadora.", "Get the token in Canvas: Account, Settings, New access token. It is only kept on this computer."), MUTED, 4) + 6;
    // calendar
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Calendario (enlace iCal)", "Calendar (iCal link)"), MUTED); y += 12;
    field(40, 12, y, APP_W - 24, M.s.ical_url, sizeof M.s.ical_url, T("Dirección secreta en formato iCal", "Secret address in iCal format"), true); y += 20;
    if (!M.s.ical_url[0] && ui.edited) { ical_msg[0] = 0; ncal = -1; }   // emptied: forget the old answer
    if (button(12, y, 70, 16, T("Probar", "Test"), B_PLAIN)) { changed(); if (M.s.ical_url[0]) { ncal = -1; str_copy(ical_msg, T("Probando...", "Testing..."), sizeof ical_msg); enqueue(JOB_ICAL, 0); } }
    y += 20;
    if (ical_msg[0]) y += wrap(12, y, APP_W - 24, ical_msg, ncal >= 0 ? GOOD : ACCENT, 3) + 2;
    y += wrap(12, y, APP_W - 24, T("En Google Calendar: Configuración, tu calendario, Dirección secreta en formato iCal.", "In Google Calendar: Settings, your calendar, Secret address in iCal format."), MUTED, 3) + 6;
    // witnesses
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Testigos", "Witnesses"), MUTED); y += 14;
    for (int i = 0; i < M.s.witnesses; i++) {
        label(16, y, M.s.witness[i].name, INK);
        bool used = false, by_rule = false;
        for (int k = 0; k < M.repeats; k++) if (M.repeat[k].free == FREE_WITNESS && M.repeat[k].witness == i) by_rule = true;
        for (int k = 0; k < M.n; k++) if (M.t[k].state == ST_PENDING && M.t[k].free == FREE_WITNESS && M.t[k].witness == i) used = true;
        if (by_rule) { const char *u = T("en una que se repite", "in a repeating task"); label(APP_W - 12 - text_w(u), y, u, MUTED); }
        else if (!locked && !used && link_text(APP_W - 52, y, T("Quitar", "Remove"))) { witness_remove(&M, i); changed(); i--; }
        y += 14;
    }
    if (M.s.witnesses < WITNESS_MAX && button(12, y, 120, 18, T("Agregar testigo", "Add a witness"), B_PLAIN)) go(S_WITNESS);
    y += 28;
    // the rest
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Idioma", "Language"), MUTED); y += 12;
    const char *langs[] = { T("Automático", "Automatic"), "English", "Español" };
    if (chips(12, y, langs, 3, &M.s.lang)) changed();
    y += 22;
    if (toggle(12, y, T("Abrir Not Meow al iniciar sesión", "Open Not Meow when I sign in"), &M.s.autostart)) { plat_autostart(M.s.autostart); changed(); }
    y += 18;
    snprintf(b, sizeof b, T("Tu mejor racha: %d días.", "Your best streak: %d days."), M.s.best_streak);
    label(12, y, b, MUTED); y += 14;
    // new versions
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Versiones nuevas", "New versions"), MUTED); y += 12;
    const char *modes[] = { T("Instalar sola", "Install by itself"), T("Solo avisarme", "Only tell me") };
    int um = M.s.update_ask ? 1 : 0;
    if (chips(12, y, modes, 2, &um)) { M.s.update_ask = um == 1; changed(); }
    y += 22;
    if (up_strip_shown()) {
        if (ups == UPS_FAILED) snprintf(b, sizeof b, T("La %s no se pudo instalar sola. Puedes bajarla de su página.", "%s could not install by itself. You can get it from its page."), upi.version);
        else snprintf(b, sizeof b, T("Hay una versión nueva: %s.", "There is a new version: %s."), upi.version);
        y += wrap(12, y, APP_W - 24, b, INK, 2) + 2;
        const char *bl = ups == UPS_FAILED || !up_can_install() ? T("Descargar", "Download") : T("Actualizar", "Update");
        if (!(up_now && ups != UPS_FAILED) && button(12, y, text_w(bl) + 20, 18, bl, B_MAIN)) up_press();
        if (link_text(text_w(bl) + 40, y + 4, T("Qué trae", "What is new"))) plat_open_url(upi.page);
        y += 24;
    } else {
        if (ups == UPS_ASKING) snprintf(b, sizeof b, "%s", T("Preguntando a GitHub...", "Asking GitHub..."));
        else if (M.s.update_checked) { char w[64]; fmt_when(M.s.update_checked, now, w, sizeof w); snprintf(b, sizeof b, T("Tienes la más nueva. Se revisó %s.", "You have the newest one. Checked %s."), w); }
        else snprintf(b, sizeof b, "%s", T("Se revisa un rato después de abrir la app.", "It checks a little after the app opens."));
        y += wrap(12, y, APP_W - 24, b, MUTED, 2) + 2;
        if (ups == UPS_IDLE && link_text(12, y, T("Revisar ahora", "Check now"))) up_tell = true;
        y += 16;
    }
    if (!plat_update_place_ok()) {
#ifdef _WIN32
        y += wrap(12, y, APP_W - 24, T("Para instalarlas sola, Not Meow tiene que estar en una carpeta donde pueda escribir, como Descargas o tu Escritorio.", "To install them by itself, Not Meow has to be in a folder it can write to, like Downloads or your Desktop."), MUTED, 3) + 4;
#else
        y += wrap(12, y, APP_W - 24, T("Para instalarlas sola, mueve Not Meow a la carpeta Aplicaciones.", "To install them by itself, move Not Meow to the Applications folder."), MUTED, 3) + 4;
#endif
    }
    snprintf(b, sizeof b, T("Not Meow %s · libre y gratis", "Not Meow %s · free and open source"), NM_VERSION);
    label(12, y, b, MUTED); y += 16;
    if (link_text(12, y, T("Ver otra vez la guía de inicio", "See the first steps again"))) { wel = 0; go(S_WELCOME); return; }
    y += 20;
    content_h = y;
    int s = ui.scroll; ui.scroll = 0; paper(ui.c, 0, 38); title_bar(T("Ajustes", "Settings")); ui.scroll = s;
}

// The tasks that repeat, and how to stop one. Also while the cat covers: today's stays.
static void repeats_screen(i64 now) {
    if (over_area(0, 32, APP_W, APP_H - 32)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > content_h - APP_H + 10) ui.scroll = content_h - APP_H + 10;
    if (ui.scroll < 0) ui.scroll = 0;
    int y = 40;
    char b[300], w[96], tb[200], clk[8];
    if (!M.repeats) y += wrap(12, y, APP_W - 24, T("Ninguna tarea se repite. Al crear una puedes hacer que se repita los días que elijas.", "No task repeats. When you make one you can have it repeat on the days you pick."), MUTED, 3);
    else y += wrap(12, y, APP_W - 24, T("Cada una crea una tarea normal los días que le tocan. Si dejas de repetirla, la tarea que ya está en tu lista se queda.", "Each one makes an ordinary task on its days. If you stop it, the task already on your list stays."), MUTED, 4) + 6;
    int stop = 0;
    for (int i = 0; i < M.repeats; i++) {
        const Repeat *r = &M.repeat[i];
        hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 7;
        label(12, y, text_fit(r->title[0] ? r->title : T("(sin título)", "(untitled)"), APP_W - 24, tb, sizeof tb), INK); y += 12;
        days_words(r->days, w, sizeof w);
        if (w[0] >= 'a' && w[0] <= 'z') w[0] = (char)(w[0] - 32);
        if (r->kind == KIND_TIME) snprintf(b, sizeof b, "%s · %d min", w, r->minutes);
        else { fmt_clock(r->due, clk); snprintf(b, sizeof b, T("%s · entrega a las %s · %s", "%s · due at %s · %s"), w, clk, free_name(r->free)); }
        y += wrap(12, y, APP_W - 24, b, MUTED, 3);
        const Block *bk = block_find(&M.s, r->block);
        fmt_day(repeat_next(r, now), now, w, sizeof w);
        int at = snprintf(b, sizeof b, T("La siguiente llega %s", "The next one arrives %s"), w);
        if (bk) snprintf(b + at, sizeof b - (size_t)at, T(" · en el bloque %s", " · in the block %s"), block_title(bk));
        else if (r->plan >= 0) { fmt_clock(r->plan, clk); snprintf(b + at, sizeof b - (size_t)at, T(" · la haces a las %s", " · doing it at %s"), clk); }
        y += wrap(12, y, APP_W - 24, b, MUTED, 3) + 3;
        bool sure = confirm_delete == r->id, seen_ = y - ui.scroll >= 38;    // not through the band on top
        const char *lab = sure ? T("Toca otra vez para dejar de repetirla", "Tap again to stop repeating it") : T("Dejar de repetir", "Stop repeating");
        if (seen_ && (sure ? button(12, y, 220, 18, lab, B_DANGER) : link_text(12, y + 4, lab))) { if (sure) stop = r->id; else confirm_delete = r->id; }
        y += 26;
    }
    if (stop) {
        bool left = false;
        for (int i = 0; i < M.n; i++) left |= M.t[i].repeat == stop && M.t[i].state == ST_PENDING;
        repeat_remove(&M, stop); confirm_delete = 0; changed();
        say(left ? T("Ya no se repite. La que está en tu lista sigue pendiente.", "It no longer repeats. The one on your list is still to do.") : T("Ya no se repite.", "It no longer repeats."));
    }
    content_h = y;
    int s = ui.scroll; ui.scroll = 0; paper(ui.c, 0, 38); title_bar(T("Tareas que se repiten", "Repeating tasks")); ui.scroll = s;
}

static void apps_screen(void) {
    title_bar(T("Apps que tapa el gato", "Apps the cat covers"));
    int y = 40;
    y += wrap(12, y, APP_W - 24, T("Estas son las que tienes abiertas. Toca las que el gato debe tapar.", "These are the ones you have open. Tap the ones the cat should cover."), MUTED, 3) + 4;
    if (over_area(0, y, APP_W, APP_H - y - 34)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > nrunning * 20 - (APP_H - y - 40)) ui.scroll = nrunning * 20 - (APP_H - y - 40);
    if (ui.scroll < 0) ui.scroll = 0;
    int top = y;
    for (int i = 0; i < nrunning; i++) {
        int ry = top + i * 20;
        if (ry - ui.scroll < top - 2 || ry - ui.scroll > APP_H - 54) continue;
        bool have = app_blocks(running[i].id);
        char tb[200];
        label(16, ry + 4, text_fit(running[i].name, APP_W - 110, tb, sizeof tb), INK);
        if (have) label(APP_W - 70, ry + 4, T("Agregada", "Added"), GOOD);
        else if (M.s.apps < APPS_MAX && button(APP_W - 80, ry, 68, 16, T("Agregar", "Add"), B_PLAIN)) { M.s.app[M.s.apps++] = running[i]; changed(); }
    }
    if (!nrunning) label(16, top + 4, T("No hay apps abiertas.", "There are no open apps."), MUTED);
    int s = ui.scroll; ui.scroll = 0;
    footer();
    if (button(12, APP_H - 27, 140, 20, T("Buscar el programa...", "Find the program..."), B_PLAIN)) plat_choose_path(P_APP, false);
    if (button(APP_W - 80, APP_H - 27, 68, 20, T("Listo", "Done"), B_MAIN)) go(apps_back);
    ui.scroll = s;
}

static void witness_screen(i64 now) {
    title_bar(T("Nuevo testigo", "New witness"));
    int y = 40;
    if (wz.stage == 0) {
        y += wrap(12, y, APP_W - 24, T("Alguien de confianza que te dé un código cuando termines. Su teléfono genera el código; tú solo lo escribes aquí.", "Someone you trust who gives you a code when you finish. Their phone makes the code; you just type it here."), INK, 4) + 6;
        label(12, y, T("Nombre", "Name"), MUTED); y += 12;
        bool enter = field(50, 12, y, 160, wz.name, sizeof wz.name, T("Mamá", "Mom"), false);
        y += 24;
        if ((button(12, y, 120, 18, T("Crear su código", "Make their code"), B_MAIN) || enter) && wz.name[0]) {
            uint8_t key[20]; plat_random(key, 20);
            base32_encode(key, 20, wz.secret, sizeof wz.secret);
            wz.stage = 1;
        }
        return;
    }
    char b[300];
    snprintf(b, sizeof b, T("Pídele a %s que escanee esto con Google Authenticator, Authy o la app de códigos que use. Solo se enseña esta vez.", "Ask %s to scan this with Google Authenticator, Authy or whatever code app they use. It is only shown this once."), wz.name);
    y += wrap(12, y, APP_W - 24, b, INK, 4) + 4;
    char link[300]; totp_link(wz.name, wz.secret, link, sizeof link);
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    if (qrcodegen_encodeText(link, tmp, qr, qrcodegen_Ecc_LOW, 1, 10, qrcodegen_Mask_AUTO, true)) {
        int n = qrcodegen_getSize(qr), px = n <= 37 ? 3 : 2, size = (n + 4) * px;
        int x0 = (APP_W - size) / 2, y0 = y;
        rect(ui.c, x0, y0, size, size, WHITE);
        for (int yy = 0; yy < n; yy++) for (int xx = 0; xx < n; xx++)
            if (qrcodegen_getModule(qr, xx, yy)) rect(ui.c, x0 + (xx + 2) * px, y0 + (yy + 2) * px, px, px, NIGHT);
        y += size + 4;
    }
    // the key in groups of four, for typing by hand
    char g[64] = ""; int gl = 0;
    for (int i = 0; wz.secret[i] && gl < 60; i++) { if (i && i % 4 == 0) g[gl++] = ' '; g[gl++] = wz.secret[i]; }
    g[gl] = 0;
    label((APP_W - text_w(g)) / 2, y, g, MUTED); y += 16;
    label(12, y, T("Escribe un código de su app para comprobar", "Type a code from their app to check"), MUTED); y += 12;
    bool enter = field(51, 12, y, 90, wz.test, sizeof wz.test, "123 456", false);
    if (button(110, y, 80, 16, T("Comprobar", "Check"), B_PLAIN) || enter) {
        wz.tested = totp_check(wz.secret, wz.test, now);
        say(wz.tested ? T("Funciona.", "It works.") : T("Ese código no coincide. Revisa que la hora de su teléfono esté bien.", "That code does not match. Check their phone's clock."));
    }
    if (button(APP_W - 92, APP_H - 30, 80, 20, T("Guardar", "Save"), wz.tested ? B_MAIN : B_PLAIN)) {
        if (!wz.tested) { say(T("Primero comprueba un código, así sabes que su app quedó bien.", "Check a code first, so you know their app is set up.")); return; }
        Witness *w = &M.s.witness[M.s.witnesses++];
        str_copy(w->name, wz.name, sizeof w->name); str_copy(w->secret, wz.secret, sizeof w->secret);
        memset(&wz, 0, sizeof wz);
        changed(); go(S_SETTINGS);
    }
}

static void exit_screen(void) {
    title_bar(T("Salida de emergencia", "Emergency exit"));
    corner_cat(EMO_SORPRESA);
    int y = 40;
    y += wrap(12, y, APP_W - 24, T("Si de verdad lo necesitas, el gato se aparta una hora. Esto reinicia tu racha.", "If you really need it, the cat steps aside for an hour. This resets your streak."), INK, 4) + 8;
    int left = wait_left(exit_since);
    if (left > 0) wait_words(y, APP_W - 24, left);
    else if (button(12, y, 200, 20, exit_then_quit ? T("Cerrar Not Meow de todos modos", "Quit Not Meow anyway") : T("Apartar al gato una hora", "Move the cat for an hour"), B_DANGER)) {
        emergency_exit(&M, plat_now()); changed(); app_save_now();
        if (exit_then_quit) plat_quit(); else go(S_HOME);
    }
}

static void luna_screen(void) {
    rect(ui.c, 0, 0, APP_W, APP_H, CREAM);
    const SprSet *s = spr_anim(WHO_LUNA, AN_SORPRESA);
    uint32_t total = 0; for (int i = 0; i < s->n; i++) total += s->ms[i];
    uint32_t t = plat_ticks() % total; int f = 0;
    while (f < s->n - 1 && t >= s->ms[f]) t -= s->ms[f++];
    Canvas big = canvas_new(s->w, s->h); clear(&big, 0);
    spr_draw(&big, s, f, 0, 0, false);
    int S = 3, x0 = (APP_W - s->w * S) / 2, y0 = 60;
    for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++) { u32 v = big.px[y * s->w + x]; if (v >> 24) rect(ui.c, x0 + x * S, y0 + y * S, S, S, v); }
    canvas_free(&big);
    int y = y0 + s->h * S + 16;
    const char *h = T("Código secreto.", "Secret code.");
    text(ui.c, h, (APP_W - text_w(h)) / 2, y, ACCENT); y += 16;
    wrap(24, y, APP_W - 48, T("Encontraste a Luna. Quiere echarse en tus apps de ahora en adelante.", "You found Luna. Luna wants to lie on your apps from now on."), INK, 4);
    if (button(40, APP_H - 60, 100, 20, T("Usar a Luna", "Use Luna"), B_MAIN)) { M.s.who = WHO_LUNA; M.s.luna_seen = true; changed(); go(S_HOME); }
    if (button(160, APP_H - 60, 100, 20, T("Luego", "Later"), B_PLAIN)) { M.s.luna_seen = true; changed(); go(S_HOME); }
}


// ---- first run: a short guide ----------------------------------------------------------------
static int numbered(int y, int n, const char *s) {
    char k[8]; snprintf(k, sizeof k, "%d.", n);
    label(14, y, k, ACCENT);
    return wrap(28, y, APP_W - 40, s, INK, 4) + 4;
}
static void welcome_screen(i64 now) {
    enum { STEPS = 5 };
    char b[300];
    title_bar(T("Primeros pasos", "First steps"));
    snprintf(b, sizeof b, T("%d de %d", "%d of %d"), wel + 1, STEPS);
    label(APP_W - WIN_BUTTONS_W - 8 - text_w(b), 12, b, MUTED);
    int y = 42;
    if (wel == 0) {
        text(ui.c, T("Un gato que tapa lo que te distrae.", "A cat that covers what distracts you."), 12, y, INK); y += 16;
        y += wrap(12, y, APP_W - 24, T("Mientras tengas pendientes, el gato se echa encima de las apps y páginas que elijas. Cuando terminas, se va solo. Elige tu gato.",
                                       "While you have things to do, the cat lies on the apps and websites you pick. When you finish, it leaves by itself. Pick your cat."), MUTED, 5) + 8;
        static const int order[] = { WHO_MISIFUS, WHO_TRIKI, WHO_DAMI, WHO_HIGGS, WHO_MOLLY, WHO_FELIX, WHO_PULGA, WHO_PANPAN, WHO_BISCUIT, WHO_LUNA };
        static const char *names[] = { "Misifus", "Triki", "Dami", "Luna", "Higgs", "Molly", "Felix", "Pulga", "Pan-Pan", "Biscuit" };
        _Static_assert(sizeof names / sizeof *names == WHO_N, "a name for every cat");
        int cats = M.s.luna ? 10 : 9;
        for (int i = 0; i < cats; i++) {   // rows of six, like in Settings
            int who = order[i], x = 12 + (i % 6) * 46, cy = y + (i / 6) * 64;
            const SprSet *sp = spr_sit(who, who == M.s.who ? EMO_CONTENTO : EMO_NEUTRAL);
            if (who == M.s.who) { rect(ui.c, x, cy, 44, 44, CREAM); frame(ui.c, x, cy, 44, 44, ACCENT); }
            spr_draw(ui.c, sp, 0, x + (44 - sp->w) / 2, cy + 42 - sp->h, false);
            if (hit(x, cy, 44, 44)) { ui.hand = true; if (ui.in->pressed) { M.s.who = who; changed(); } }
            label(x + (44 - text_w(names[who])) / 2, cy + 48, names[who], who == M.s.who ? INK : MUTED);
        }
    } else if (wel == 1) {
        text(ui.c, T("¿Qué apps tapa el gato?", "Which apps does the cat cover?"), 12, y, INK); y += 16;
        y += wrap(12, y, APP_W - 24, T("Abre las apps que te distraen (juegos, redes, video) y elígelas de la lista. Puedes cambiarlas después en Ajustes, menos mientras el gato esté echado.",
                                       "Open the apps that distract you (games, social, video) and pick them from the list. You can change them later in Settings, except while the cat is lying down."), MUTED, 5) + 8;
        if (!M.s.apps) { label(14, y, T("Todavía ninguna.", "None yet."), INK); y += 14; }
        for (int i = 0; i < M.s.apps && i < 6; i++) { label(16, y, M.s.app[i].name[0] ? M.s.app[i].name : M.s.app[i].id, INK); y += 14; }
        if (M.s.apps > 6) { snprintf(b, sizeof b, T("y %d más", "and %d more"), M.s.apps - 6); label(16, y, b, MUTED); y += 14; }
        y += 6;
        if (button(12, y, 110, 18, T("Elegir apps", "Pick apps"), B_PLAIN)) { go(S_APPS); apps_back = S_WELCOME; }
    } else if (wel == 2) {
        text(ui.c, T("Canvas de tu escuela (opcional)", "Your school's Canvas (optional)"), 12, y, INK); y += 16;
        y += wrap(12, y, APP_W - 24, T("Así tus tareas llegan solas y el gato se va en cuanto las entregas.", "Your assignments come in by themselves, and the cat leaves as soon as you hand them in."), MUTED, 3) + 6;
        field(50, 12, y, APP_W - 24, M.s.canvas_url, sizeof M.s.canvas_url, T("Dirección de Canvas de tu escuela", "Your school's Canvas address"), false); y += 22;
        if (M.s.canvas_url[0]) {
            if (link_text(14, y, T("Abrir mi Canvas en Configuración", "Open my Canvas settings"))) {
                char h[URL_MAX], u[URL_MAX + 40];
                str_copy(h, M.s.canvas_url, sizeof h);
                for (size_t L = strlen(h); L && h[L - 1] == '/'; L--) h[L - 1] = 0;
                snprintf(u, sizeof u, "%s%s/profile/settings", strncmp(h, "http", 4) ? "https://" : "", h);
                plat_open_url(u);
            }
            y += 16;
        }
        y += numbered(y, 1, T("En Canvas: Cuenta, Configuración.", "In Canvas: Account, Settings."));
        y += numbered(y, 2, T("Baja a Integraciones aprobadas y toca Nuevo token de acceso.", "Scroll to Approved integrations and press New access token."));
        y += numbered(y, 3, T("Ponle de nombre Not Meow, genera el token y pégalo aquí.", "Name it Not Meow, generate the token and paste it here."));
        field(51, 12, y, APP_W - 24, M.s.canvas_token, sizeof M.s.canvas_token, T("Token de acceso", "Access token"), true); y += 22;
        if (button(12, y, 70, 16, T("Probar", "Test"), B_PLAIN)) {
            changed();
            if (!canvas_ready()) str_copy(canvas_msg, T("Pon la dirección de tu Canvas y el token.", "Fill in your Canvas address and the token."), sizeof canvas_msg);
            else { str_copy(canvas_msg, T("Probando...", "Testing..."), sizeof canvas_msg); enqueue(JOB_SELF, 0); }
        }
        if (toggle(92, y + 3, T("Traer mis tareas solas", "Bring my assignments in"), &M.s.canvas_import)) changed();
        y += 20;
        if (canvas_msg[0]) wrap(12, y, APP_W - 24, canvas_msg, canvas_ok ? GOOD : ACCENT, 2);
    } else if (wel == 3) {
        text(ui.c, T("Tu calendario (opcional)", "Your calendar (optional)"), 12, y, INK); y += 16;
        y += wrap(12, y, APP_W - 24, T("Con el enlace secreto de Google Calendar puedes volver tareas tus clases y eventos.", "With Google Calendar's secret link you can turn classes and events into tasks."), MUTED, 3) + 6;
        if (link_text(14, y, T("Abrir Configuración de Google Calendar", "Open Google Calendar settings"))) plat_open_url("https://calendar.google.com/calendar/r/settings");
        y += 16;
        y += numbered(y, 1, T("A la izquierda, en Configuración de mis calendarios, elige tu calendario.", "On the left, under Settings for my calendars, pick your calendar."));
        y += numbered(y, 2, T("Baja a Integrar el calendario.", "Scroll to Integrate calendar."));
        y += numbered(y, 3, T("Copia la Dirección secreta en formato iCal y pégala aquí. No la compartas.", "Copy the Secret address in iCal format and paste it here. Keep it to yourself."));
        field(52, 12, y, APP_W - 24, M.s.ical_url, sizeof M.s.ical_url, T("Dirección secreta en formato iCal", "Secret address in iCal format"), true); y += 22;
        if (!M.s.ical_url[0] && ui.edited) { ical_msg[0] = 0; ncal = -1; }   // emptied: forget the old answer
        if (button(12, y, 70, 16, T("Probar", "Test"), B_PLAIN)) { changed(); if (M.s.ical_url[0]) { ncal = -1; str_copy(ical_msg, T("Probando...", "Testing..."), sizeof ical_msg); enqueue(JOB_ICAL, 0); } }
        y += 20;
        if (ical_msg[0]) wrap(12, y, APP_W - 24, ical_msg, ncal >= 0 ? GOOD : ACCENT, 2);
    } else {
        text(ui.c, T("También en el navegador (opcional)", "In the browser too (optional)"), 12, y, INK); y += 16;
        y += wrap(12, y, APP_W - 24, T("Con la extensión de Not Meow, el gato también tapa las páginas que elijas en Chrome, Edge, Brave o Firefox. Solo funciona con esta app abierta.",
                                       "With the Not Meow extension, the cat also covers the websites you pick in Chrome, Edge, Brave or Firefox. It only works while this app is open."), MUTED, 5) + 8;
        y += extension_button(y) + 4;
        if (extension_seen(now)) label(14, y, T("La extensión ya está conectada.", "The extension is connected."), GOOD);
    }
    footer();
    if (wel > 0 && button(12, APP_H - 27, 68, 20, T("Atrás", "Back"), B_PLAIN)) { wel--; ui.focus = ui.focus_next = 0; }
    bool optional = wel >= 2 && wel <= 4;
    if (wel < STEPS - 1) {
        if (optional && button(APP_W - 160, APP_H - 27, 68, 20, T("Saltar", "Skip"), B_QUIET)) { wel++; ui.focus = ui.focus_next = 0; }
        if (button(APP_W - 80, APP_H - 27, 68, 20, T("Siguiente", "Next"), B_MAIN)) { wel++; ui.focus = ui.focus_next = 0; changed(); }
    } else if (button(APP_W - 80, APP_H - 27, 68, 20, T("Empezar", "Start"), B_MAIN)) { changed(); go(S_HOME); }
}

static void plan_screen(i64 now) {
    Task *t = task_find(&M, open_task);
    if (!t || t->state != ST_PENDING) { go(S_HOME); return; }
    title_bar(T("Cuándo la haces", "When you will do it"));
    char w[64], b[200];
    int y = 40;
    y += wrap(12, y, APP_W - 24, t->title, INK, 2) + 2;
    if (t->kind == KIND_TIME) { fmt_day(t->due, now, w, sizeof w); snprintf(b, sizeof b, T("%d min de enfoque · %s", "%d min of focus · %s"), t->minutes, w); }
    else { fmt_when(t->due, now, w, sizeof w); snprintf(b, sizeof b, T("Se entrega %s", "Due %s"), w); }
    y += wrap(12, y, APP_W - 24, b, MUTED, 2) + 10;
    if (task_counts(&M, t, now)) {
        wrap(12, y, APP_W - 24, T("El gato ya está tapando por esta tarea, así que ahora no se puede mover. Cuando la acabes, se va.", "The cat is already covering for this task, so it cannot be moved now. Once you finish it, the cat leaves."), ACCENT, 4);
        return;
    }
    plan_widget(y, &np, now, t->kind, t->kind == KIND_TIME ? days_apart(now, t->due) : -1);
    if (screen != S_PLAN) return;
    if (button(12, APP_H - 30, 120, 20, T("Guardar", "Save"), B_MAIN)) {
        const char *e = plan_apply(t, &np, now);
        if (e) say(e); else { changed(); go(S_TASK); }
    }
}

static void block_screen(i64 now) {
    Block *cur = block_find(&M.s, bz.id);
    bool busy = cur && block_working(&M, now) == cur;     // in a work turn: it stays as it is until the break
    if (over_area(0, 32, APP_W, APP_H - 66)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > content_h - (APP_H - 34) + 10) ui.scroll = content_h - (APP_H - 34) + 10;
    if (ui.scroll < 0) ui.scroll = 0;
    char b[200];
    int y = 40;
    if (busy) y += wrap(12, y, APP_W - 24, T("Ahora es turno de trabajo en este bloque. Podrás cambiarlo en el descanso o cuando termine.", "It is a work turn in this block now. You can change it in the break or once it ends."), ACCENT, 3) + 6;
    label(12, y, T("Nombre", "Name"), MUTED); y += 12;
    field(60, 12, y, APP_W - 24, bz.name, sizeof bz.name, T("Tarde de estudio", "Study afternoon"), false); y += 22;
    label(12, y, T("Cuándo", "When"), MUTED); y += 12;
    const char *how[] = { T("Cada semana", "Every week"), T("Una vez", "Just once") };
    chips(12, y, how, 2, &bz.once); y += 20;
    if (!bz.once) day_buttons(12, y, 30, 34, &bz.days);
    else {
        char d[48]; fmt_day(day_start_of(now) + (i64)bz.day * 86400 + 43200, now, d, sizeof d);
        stepper(12, y, 170, d, &bz.day, 0, 120, 1);
    }
    y += 22;
    {
        int fx = 18 + text_w(T("de", "from")), tx = fx + 58;
        label(12, y + 4, T("de", "from"), INK);
        field(61, fx, y, 50, bz.start, sizeof bz.start, "16:00", false);
        label(tx, y + 4, T("a", "to"), INK);
        field(62, tx + text_w(T("a", "to")) + 6, y, 50, bz.end, sizeof bz.end, "19:00", false);
    }
    y += 24;
    label(12, y, T("Trabajo", "Work"), MUTED); label(160, y, T("Descanso", "Break"), MUTED); y += 12;
    snprintf(b, sizeof b, "%d min", bz.work);
    stepper(12, y, 130, b, &bz.work, 10, 180, 5);
    if (bz.rest) snprintf(b, sizeof b, "%d min", bz.rest); else str_copy(b, T("sin descanso", "no break"), sizeof b);
    stepper(160, y, 130, b, &bz.rest, 0, 60, 5);
    y += 22;
    int a = parse_hhmm(bz.start), z = parse_hhmm(bz.end);
    if (a >= 0 && z > a) {
        int len = z - a, cyc = bz.work + bz.rest, turns = len / cyc + (len % cyc > 0);
        if (!bz.rest) str_copy(b, T("El gato tapa todo el bloque mientras quede algo pendiente en él.", "The cat covers the whole block while something in it is pending."), sizeof b);
        else snprintf(b, sizeof b, turns == 1 ? T("Cabe 1 turno de trabajo. En los descansos el gato te deja libre.", "1 work turn fits. In the breaks the cat leaves you alone.")
                                              : T("Caben %d turnos de trabajo. En los descansos el gato te deja libre.", "%d work turns fit. In the breaks the cat leaves you alone."), turns);
        y += wrap(12, y, APP_W - 24, b, MUTED, 3) + 6;
    }
    hline(ui.c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
    label(12, y, T("Tareas en este bloque", "Tasks in this block"), MUTED); y += 14;
    int shown = 0;
    for (int i = 0; i < M.n; i++) {
        Task *t = &M.t[i];
        if (t->state != ST_PENDING) continue;
        bool locked = task_counts(&M, t, now) && !busy, v = bz_has(t->id);
        char tbuf[200];
        const char *tb = text_fit(t->title[0] ? t->title : T("(sin título)", "(untitled)"), APP_W - 60, tbuf, sizeof tbuf);
        if (locked || busy) {
            box(ui.c, 12, y - ui.scroll, 10, 10, v ? MUTED : FIELD, MUTED);
            text(ui.c, tb, 27, y + 1 - ui.scroll, MUTED);
            if (locked && !busy) { y += 12; label(27, y, T("El gato ya tapa por esta: no se puede mover.", "The cat already covers for this one: it stays."), MUTED); }
        } else if (toggle(12, y, tb, &v)) bz_set(t->id, v);
        y += 16; shown++;
    }
    if (!shown) y += wrap(12, y, APP_W - 24, T("No tienes tareas pendientes. Puedes guardar el bloque y elegirlo después al crear una tarea.", "You have no pending tasks. You can save the block and pick it later when you make a task."), MUTED, 3);
    y += 10;
    content_h = y;
    int sc = ui.scroll; ui.scroll = 0;
    paper(ui.c, 0, 38); title_bar(bz.id ? T("Bloque de trabajo", "Work block") : T("Nuevo bloque", "New block"));
    footer();
    if (busy) { ui.scroll = sc; return; }
    if (button(8, APP_H - 27, 100, 20, T("Guardar", "Save"), B_MAIN)) {
        const char *err = 0;
        if (a < 0 || z < 0) err = T("Las horas no se entienden. Usa algo como 16:00.", "Those times are not valid. Use something like 4:00 pm.");
        else if (z <= a) err = T("El bloque tiene que terminar después de empezar, el mismo día.", "The block has to end after it starts, on the same day.");
        else if (!bz.once && !bz.days) err = T("Elige al menos un día.", "Pick at least one day.");
        else if (bz.once && bz.day == 0) { When w = when_of(now); if (z <= w.h * 60 + w.mi) err = T("Esa hora de hoy ya pasó.", "That time today has already passed."); }
        Block *k = 0;
        if (!err && !(k = cur ? cur : block_add(&M.s))) err = T("Ya tienes demasiados bloques.", "You have too many blocks.");
        if (err) say(err);
        else {
            str_copy(k->name, bz.name, sizeof k->name);
            k->days = bz.once ? 0 : bz.days;
            k->date = bz.once ? day_key(day_start_of(now) + (i64)bz.day * 86400 + 43200) : 0;
            k->start = a; k->end = z > 1440 ? 1440 : z; k->work = bz.work; k->rest = bz.rest;
            for (int i = 0; i < M.n; i++) {
                Task *t = &M.t[i];
                if (t->state != ST_PENDING || task_counts(&M, t, now)) continue;
                if (bz_has(t->id)) { t->block = k->id; t->plan_at = 0; }
                else if (t->block == k->id) t->block = 0;
            }
            changed();
            int id = k->id, back = bz.back;
            if (back == S_NEW) nt_keep = true;
            go(back);
            if (back == S_NEW || back == S_PLAN) { np.mode = PLAN_BLOCK; np.block = id; }
        }
    }
    if (cur) {
        const char *lab = confirm_delete == -cur->id ? T("Toca otra vez para borrarlo", "Tap again to delete it") : T("Borrar bloque", "Delete block");
        if (link_text(APP_W - 10 - text_w(lab), APP_H - 20, lab)) {
            if (confirm_delete != -cur->id) confirm_delete = -cur->id;
            else { block_remove(&M, cur->id); changed(); go(bz.back); }
        }
    }
    ui.scroll = sc;
}

// Minimize and close, drawn by the app in the top right corner, since the window has no frame.
static void window_buttons(void) {
    if (!drag_h) drag_h = 24;                       // a screen with no band still has a strip to drag
    int ks = ui.scroll; ui.scroll = 0;
    int y = drag_h >= 40 ? 12 : 7, xc = APP_W - 6 - 18, xm = xc - 4 - 18;
    bool over_m = hit(xm, y, 18, 18), over_c = hit(xc, y, 18, 18);
    if (button(xm, y, 18, 18, "", B_QUIET)) plat_minimize_main();
    if (button(xc, y, 18, 18, "", B_QUIET)) plat_hide_main();
    int dm = over_m && ui.in->down ? 1 : 0, dc = over_c && ui.in->down ? 1 : 0;
    rect(ui.c, xm + 5, y + 10 + dm, 8, 2, INK);                              // a dash
    u32 xcol = over_c ? ACCENT : INK;
    for (int i = 0; i < 7; i++) {                                            // a cross, two pixels thick
        int yy = y + 5 + i + dc;
        put(ui.c, xc + 5 + i, yy, xcol); put(ui.c, xc + 6 + i, yy, xcol);
        put(ui.c, xc + 11 - i, yy, xcol); put(ui.c, xc + 12 - i, yy, xcol);
    }
    ui.scroll = ks;
}

// ---- friends -----------------------------------------------------------------------------
static void fmt_minutes(int m, char *out, int cap) {
    if (m < 60) snprintf(out, (size_t)cap, "%d min", m);
    else if (m % 60) snprintf(out, (size_t)cap, "%d h %d min", m / 60, m % 60);
    else snprintf(out, (size_t)cap, "%d h", m / 60);
}
static void friends_screen(i64 now) {
    if (over_area(0, 32, APP_W, APP_H - 32)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > content_h - APP_H + 20) ui.scroll = content_h - APP_H + 20;
    if (ui.scroll < 0) ui.scroll = 0;
    Canvas *c = ui.c; char b[300], t1[64], t2[64];
    int y = 42;
    bool busy = gjob != GJ_NONE || ngq;
    if (!M.s.group_code[0]) {
        y += wrap(12, y, APP_W - 24, T("Haz un grupo con tus amigos: cada quien ve cuánto se enfocó cada uno esta semana, y pueden apostar croquetas a sus metas.", "Make a group with your friends: everyone sees how much each one focused this week, and you can bet croquetas on your goals."), INK, 4) + 8;
        label(12, y, T("Tu nombre (lo ven tus amigos)", "Your name (your friends see it)"), MUTED); y += 12;
        field(80, 12, y, APP_W - 24, M.s.my_name, 25, T("Como te dicen", "What they call you"), false); y += 24;
        label(12, y, T("Nombre del grupo", "Group name"), MUTED); y += 12;
        field(81, 12, y, APP_W - 24, g_new_group, 25, T("Ingeniería, el salón, los de siempre", "Class, the team, the usual ones"), false); y += 22;
        if (button(12, y, 110, 18, T("Crear grupo", "Make a group"), B_MAIN) && !busy) {
            if (!M.s.my_name[0]) g_say(T("Primero escribe tu nombre.", "First write your name."), true);
            else { g_msg[0] = 0; if (!M.s.token[0]) g_enqueue(GJ_REGISTER); g_enqueue(GJ_CREATE); }
        }
        y += 28; hline(c, 8, y - ui.scroll, APP_W - 16, SHADOW); y += 8;
        label(12, y, T("¿Te pasaron un código?", "Did someone give you a code?"), MUTED); y += 12;
        field(82, 12, y, 90, g_code_in, 7, "ABCDEF", false);
        for (char *k = g_code_in; *k; k++) if (*k >= 'a' && *k <= 'z') *k -= 32;
        if (button(110, y, 70, 16, T("Unirme", "Join"), B_PLAIN) && !busy) {
            if (!M.s.my_name[0]) g_say(T("Primero escribe tu nombre.", "First write your name."), true);
            else if (strlen(g_code_in) != 6) g_say(T("El código tiene 6 letras.", "The code has 6 letters."), true);
            else { g_msg[0] = 0; if (!M.s.token[0]) g_enqueue(GJ_REGISTER); g_enqueue(GJ_JOIN); }
        }
        y += 26;
        if (busy) { y += wrap(12, y, APP_W - 24, T("Hablando con el servidor de grupos...", "Talking to the groups server..."), MUTED, 2) + 4; }
        else if (g_msg[0]) y += wrap(12, y, APP_W - 24, g_msg, g_msg_bad ? ACCENT : GOOD, 3) + 4;
        y += wrap(12, y, APP_W - 24, T("Tus amigos ven tu nombre, tu gato, tu racha y tus minutos de enfoque. Nunca tus tareas ni tus apps.", "Your friends see your name, your cat, your streak and your focus minutes. Never your tasks or your apps."), MUTED, 3) + 4;
    } else {
        text(c, M.s.group_name[0] ? M.s.group_name : T("Tu grupo", "Your group"), 12, y - ui.scroll, INK);
        snprintf(b, sizeof b, T("Código: %s", "Code: %s"), M.s.group_code);
        text(c, b, APP_W - 12 - text_w(b), y - ui.scroll, ACCENT); y += 12;
        y += wrap(12, y, APP_W - 24, T("Pasa el código a tus amigos para que se unan.", "Give the code to your friends so they can join."), MUTED, 2) + 6;
        // your goal for the week
        char wk[10]; iso_week(now, wk);
        int mine = focus_this_week(&M.s, now);
        box(c, 8, y - ui.scroll, APP_W - 16, 58, CREAM, INK);
        if (M.s.bet_week[0] && !strcmp(M.s.bet_week, wk)) {
            fmt_minutes(M.s.bet_goal, t1, sizeof t1); fmt_minutes(mine, t2, sizeof t2);
            snprintf(b, sizeof b, T("Tu reto: %s esta semana, con %d croquetas.", "Your goal: %s this week, with %d croquetas."), t1, M.s.bet);
            text(c, b, 16, y + 7 - ui.scroll, INK);
            int bw = APP_W - 34, fill = M.s.bet_goal ? bw * (mine > M.s.bet_goal ? M.s.bet_goal : mine) / M.s.bet_goal : 0;
            box(c, 16, y + 21 - ui.scroll, bw + 2, 8, PAPER, INK); rect(c, 17, y + 22 - ui.scroll, fill, 6, mine >= M.s.bet_goal ? GOOD : ACCENT);
            snprintf(b, sizeof b, T("Llevas %s. El martes se reparte.", "You have %s. It is shared out on Tuesday."), t2);
            text(c, b, 16, y + 36 - ui.scroll, MUTED);
        } else {
            text(c, T("Reto de esta semana", "This week's goal"), 16, y + 6 - ui.scroll, INK);
            snprintf(t1, sizeof t1, T("%d h", "%d h"), g_goal_h);
            text(c, T("Meta", "Goal"), 16, y + 22 - ui.scroll, MUTED);
            stepper(48, y + 18, 70, t1, &g_goal_h, 1, 40, 1);
            snprintf(t2, sizeof t2, "%d", g_bet);
            text(c, T("Apuesta", "Bet"), 128, y + 22 - ui.scroll, MUTED);
            stepper(170, y + 18, 60, t2, &g_bet, BET_MIN, BET_MAX, 10);
            croqueta(234, y + 24);
            if (button(16, y + 37, 80, 16, T("Apostar", "Bet"), g_bet <= bet_max(&M.s) ? B_MAIN : B_PLAIN) && !busy) {
                if (g_bet > bet_max(&M.s)) {
                    if (bet_max(&M.s) < BET_MIN) snprintf(b, sizeof b, T("Para apostar necesitas al menos %d croquetas.", "You need at least %d croquetas to bet."), 2 * BET_MIN);
                    else snprintf(b, sizeof b, T("Puedes apostar hasta la mitad de tus croquetas: %d.", "You can bet up to half your croquetas: %d."), bet_max(&M.s));
                    g_say(b, true);
                }
                else g_enqueue(GJ_BET);
            }
            text(c, T("Quien cumple se lleva lo de quien no.", "Who makes it takes what the others lost."), 102, y + 41 - ui.scroll, MUTED);
        }
        y += 64;
        if (g_msg[0]) y += wrap(12, y, APP_W - 24, g_msg, g_msg_bad ? ACCENT : GOOD, 3) + 4;
        label(12, y, T("Esta semana", "This week"), MUTED); y += 12;
        if (!gv_ok) { y += wrap(12, y, APP_W - 24, busy || g_busy_view ? T("Preguntando cómo van...", "Asking how everyone is doing...") : T("No se pudo leer el grupo.", "Could not read the group."), MUTED, 2) + 4; }
        for (int i = 0; gv_ok && i < gv.n; i++) {
            Friend *f = &gv.f[i];
            int ry = y - ui.scroll;
            box(c, 8, ry, APP_W - 16, 46, f->me ? VANILLA : CREAM, f->me ? INK : SHADOW);
            const SprSet *cs = spr_sit(f->who, f->minutes ? EMO_CONTENTO : EMO_NEUTRAL);
            spr_draw_dressed(c, cs, 0, 12, ry + 44 - cs->h, false, f->acc);
            snprintf(b, sizeof b, "%d. %s%s", i + 1, f->name, f->me ? T(" (tú)", " (you)") : "");
            text(c, b, 52, ry + 6, INK);
            fmt_minutes(f->minutes, t1, sizeof t1);
            if (f->streak) snprintf(b, sizeof b, T("%s de enfoque · racha de %d", "%s of focus · %d-day streak"), t1, f->streak);
            else snprintf(b, sizeof b, T("%s de enfoque", "%s of focus"), t1);
            text(c, b, 52, ry + 18, MUTED);
            if (f->bet && f->goal) {
                int bw = APP_W - 70, fill = bw * (f->minutes > f->goal ? f->goal : f->minutes) / f->goal;
                box(c, 52, ry + 31, bw + 2, 6, PAPER, SHADOW); rect(c, 53, ry + 32, fill, 4, f->minutes >= f->goal ? GOOD : ACCENT);
            }
            y += 50;
        }
        y += 6;
        if (link_text(12, y, T("Actualizar", "Refresh")) && !busy) { g_enqueue(GJ_HOURS); g_enqueue(GJ_VIEW); }
        if (link_text(APP_W - 12 - text_w(T("Salir del grupo", "Leave the group")), y, T("Salir del grupo", "Leave the group")) && !busy) g_enqueue(GJ_LEAVE);
        y += 20;
    }
    content_h = y;
    int sc = ui.scroll; ui.scroll = 0; paper(c, 0, 38); title_bar(T("Amigos", "Friends")); ui.scroll = sc;
}

// ---- the shop ---------------------------------------------------------------------------
static void shop_row(int it, int y, i64 now) {
    (void)now;
    const Item *i = shop_item(it);
    Canvas *c = ui.c;
    bool owned = item_owned(&M.s, it), on = item_is_bed(it) ? worn_bed(&M.s) == it - IT_BED0 : worn_acc(&M.s) == it;
    int ry = y - ui.scroll;
    box(c, 8, ry, APP_W - 16, 30, on ? VANILLA : CREAM, owned ? INK : SHADOW);
    box(c, 13, ry + 3, 24, 24, PAPER, 0);
    if (item_is_bed(it)) {                                   // a bed is wide: show it smaller, every other pixel
        const SprBed *b = spr_bed(it - IT_BED0);
        Canvas one = canvas_new(52, 20); clear(&one, 0);
        spr_draw(&one, b->back, 0, 1, 2, false);
        if (b->front) spr_draw(&one, b->front, 0, b->fx, 2 + b->fy - b->by, false);
        for (int yy = 0; yy < 10; yy++) for (int xx = 0; xx < 26; xx++) { u32 v = one.px[(yy * 2) * 52 + xx * 2]; if (v >> 24) put(c, 12 + xx, ry + 10 + yy, v); }
        canvas_free(&one);
    } else {
        const SprSet *p = spr_acc(it)->pic;
        spr_draw(c, p, 0, 25 - p->w / 2, ry + 15 - p->h / 2, false);
    }
    const char *name = es() ? i->es : i->en;
    text(c, name, 44, ry + 5, owned ? INK : MUTED);
    char sub[120];
    if (item_is_bed(it) && owned) str_copy(sub, on ? T("Ahí duerme", "Sleeps on it") : T("Ya es tuya", "Already yours"), sizeof sub);
    else if (!item_is_bed(it) && M.s.who == WHO_LUNA && !spr_acc(it)->luna && (owned || !i->streak))
        str_copy(sub, T("Luna no lo usa: ya trae su paliacate", "Luna skips it: she has her bandana"), sizeof sub);
    else if (i->streak && !owned) snprintf(sub, sizeof sub, T("Con una racha de %d días (tu mejor: %d)", "With a %d-day streak (your best: %d)"), i->streak, M.s.best_streak);
    else if (owned && on) str_copy(sub, T("Lo trae puesto", "Wearing it"), sizeof sub);
    else if (i->streak) snprintf(sub, sizeof sub, T("Ganado con una racha de %d días", "Earned with a %d-day streak"), i->streak);
    else if (owned) str_copy(sub, T("Ya es tuyo", "Already yours"), sizeof sub);
    else snprintf(sub, sizeof sub, T("%d croquetas", "%d croquetas"), i->price);
    text(c, sub, 44, ry + 16, MUTED);
    const char *bl = 0; int style = B_PLAIN;
    if (owned) bl = on ? T("Quitar", "Take off") : T("Poner", "Put on");
    else if (!i->streak) { bl = T("Comprar", "Buy"); style = M.s.coins >= i->price ? B_MAIN : B_PLAIN; }
    if (!bl) return;
    int bw = text_w(bl) + 18;
    if (button(APP_W - 14 - bw, y + 6, bw, 18, bl, style)) {
        char msg2[160];
        if (owned) { shop_wear(&M.s, it); changed(); return; }
        int r = shop_buy(&M.s, it);
        if (r == BUY_SHORT) { snprintf(msg2, sizeof msg2, T("Te faltan %d croquetas.", "You need %d more croquetas."), i->price - M.s.coins); say(msg2); return; }
        if (r == BUY_OK) {
            shop_wear(&M.s, it); changed();
            static const char *names[] = { "Misifus", "Triki", "Dami", "Luna", "Higgs", "Molly", "Felix", "Pulga", "Pan-Pan", "Biscuit" };
            _Static_assert(sizeof names / sizeof *names == WHO_N, "a name for every cat");
            if (item_is_bed(it)) snprintf(msg2, sizeof msg2, T("%s ya tiene dónde dormir.", "%s has a new bed."), names[M.s.who]);
            else snprintf(msg2, sizeof msg2, T("%s ya lo trae puesto.", "%s is wearing it now."), names[M.s.who]);
            say(msg2);
        }
    }
}
static int shop_h;
static void shop_screen(i64 now) {
    if (over_area(0, 104, APP_W, APP_H - 104)) ui.scroll -= ui.in->wheel;
    if (ui.scroll > shop_h - (APP_H - 104)) ui.scroll = shop_h - (APP_H - 104);
    if (ui.scroll < 0) ui.scroll = 0;
    Canvas *c = ui.c; char b[160];
    int y = 112;
    label(12, y, T("Accesorios", "Accessories"), MUTED); y += 12;
    for (int it = 0; it < ACC_N; it++) { shop_row(it, y, now); y += 33; }
    y += 6;
    label(12, y, T("Camitas", "Beds"), MUTED); y += 12;
    for (int it = IT_BED0; it < IT_N; it++) { shop_row(it, y, now); y += 33; }
    shop_h = y - 104 + 8;
    // the top stays: the cat with what it wears, and your croquetas
    int s = ui.scroll; ui.scroll = 0;
    paper(c, 0, 104);
    title_bar(T("Tienda", "Shop"));
    box(c, 8, 38, APP_W - 16, 62, CREAM, INK);
    const SprSet *sit = spr_sit(M.s.who, EMO_CONTENTO);
    spr_draw_dressed(c, sit, 0, 16, 96 - sit->h, false, my_acc());
    const SprSet *lie = spr_anim(M.s.who, AN_ECHADO);
    const SprBed *bed = spr_bed(my_bed());
    int lx = 56, edge = 88;
    hline(c, lx - 2, edge, 64, MUTED);                            // a window's top edge for it to lie on
    if (bed) spr_draw(c, bed->back, 0, lx + bed->bx, edge + bed->by, false);
    spr_draw_dressed(c, lie, 0, lx, edge - lie->ay, false, my_acc());
    if (bed && bed->front) spr_draw(c, bed->front, 0, lx + bed->fx, edge + bed->fy, false);
    croqueta(132, 50);
    snprintf(b, sizeof b, T("%d croquetas", "%d croquetas"), M.s.coins);
    text(c, b, 143, 49, INK);
    int left = COINS_DAY_MAX - (M.s.coins_day == day_key(now) ? M.s.coins_today : 0);
    snprintf(b, sizeof b, T("Hoy puedes ganar %d más.", "You can earn %d more today."), left);
    text_wrap(c, b, 132, 62, APP_W - 144, MUTED, 2);
    text_wrap(c, T("Se ganan al terminar tareas y turnos.", "Earned by finishing tasks and turns."), 132, 74, APP_W - 144, MUTED, 2);
    hline(c, 8, 104, APP_W - 16, SHADOW);
    ui.scroll = s;
}

// ---- the week's summary -----------------------------------------------------------------
static void fmt_bar(int secs, char *out, int cap) {        // short, to fit over a bar
    int m = secs / 60;
    if (secs && !m) snprintf(out, (size_t)cap, "<1 min");
    else if (m < 60) snprintf(out, (size_t)cap, m ? "%d min" : "%d", m);
    else if (m % 60) snprintf(out, (size_t)cap, "%d h %d", m / 60, m % 60);
    else snprintf(out, (size_t)cap, "%d h", m / 60);
}
static void fmt_date(int key, bool wday, char *out, int cap) {   // "lun 11 ene", or without the day of the week
    char b[48]; fmt_day(time_of(key / 10000, key / 100 % 100, key % 100, 12, 0, 0), 0, b, sizeof b);
    char *sp = strchr(b, ' ');
    str_copy(out, wday || !sp ? b : sp + 1, (size_t)cap);
}
static void week_words(i64 now, const Week *w, char *out, int cap) {   // next to the week before, or why not
    static const char *dES[] = { "lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo" };
    static const char *dEN[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    int diff; char than[120], t[64];
    if (!history_compare(&M.s, now, week_back, &diff)) {
        if (M.s.hist_from <= w->d[0].day) { str_copy(out, T("Aún no hay otra semana completa para comparar.", "There is no other full week to compare with yet."), (size_t)cap); return; }
        fmt_date(M.s.hist_from, true, t, sizeof t);
        snprintf(out, (size_t)cap, T("Los días se cuentan desde el %s.", "Days are counted since %s."), t);
        return;
    }
    if (week_back) str_copy(than, T("la semana anterior", "the week before"), sizeof than);
    else if (w->begun == 1) str_copy(than, T("el lunes pasado", "last Monday"), sizeof than);
    else snprintf(than, sizeof than, T("de lunes a %s de la semana pasada", "Monday to %s of last week"), es() ? dES[w->begun - 1] : dEN[w->begun - 1]);
    if (!diff) { snprintf(out, (size_t)cap, T("Lo mismo que %s.", "The same as %s."), than); return; }
    fmt_minutes(diff < 0 ? -diff : diff, t, sizeof t);
    snprintf(out, (size_t)cap, diff > 0 ? T("%s más que %s.", "%s more than %s.") : T("%s menos que %s.", "%s less than %s."), t, than);
}
static void week_screen(i64 now) {
    static const char *dES[] = { "lun", "mar", "mié", "jue", "vie", "sáb", "dom" }, *dEN[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
    Canvas *c = ui.c; char b[240], t1[64], t2[64];
    title_bar(T("Resumen semanal", "Weekly summary"));
    // which week, and the arrows
    int most = history_back(&M.s, now);
    if (week_back > most) week_back = most;
    if (week_back < most && button(8, 38, 20, 18, "<", B_PLAIN)) week_back++;
    if (week_back > 0 && button(APP_W - 28, 38, 20, 18, ">", B_PLAIN)) week_back--;
    Week w; history_week(&M.s, now, week_back, &w);
    fmt_date(w.d[0].day, false, t1, sizeof t1); fmt_date(w.d[6].day, false, t2, sizeof t2);
    if (week_back > 1) snprintf(b, sizeof b, T("Hace %d semanas · %s - %s", "%d weeks ago · %s - %s"), week_back, t1, t2);
    else snprintf(b, sizeof b, "%s · %s - %s", week_back ? T("Semana pasada", "Last week") : T("Esta semana", "This week"), t1, t2);
    text(c, b, (APP_W - text_w(b)) / 2, 43, INK);
    // a bar for each day, with its time written over it
    panel(8, 62, APP_W - 16, 134);
    if (!w.any) {
        const char *none = week_back ? T("No hay datos de esa semana.", "There is no data for that week.") : T("Aún no hay datos de esta semana.", "There is no data for this week yet.");
        text(c, none, (APP_W - text_w(none)) / 2, 118, MUTED);
        if (!week_back) {
            const char *more = T("Aquí verás tu enfoque de cada día.", "Your focus of each day will show here.");
            text(c, more, (APP_W - text_w(more)) / 2, 132, MUTED);
        }
    } else {
        const int base = 172, tall = 84, cw = 40;
        int top = 3600;                                     // a full bar is at least an hour, so a few minutes look like a few
        for (int i = 0; i < 7; i++) if (w.d[i].secs > top) top = w.d[i].secs;
        for (int i = 0; i < 7; i++) {
            const HistDay *d = &w.d[i];
            int x = 10 + i * cw, mid = x + cw / 2;
            bool today = !week_back && i == w.begun - 1, begun = i < w.begun;
            if (today) box(c, x + 1, 66, cw - 2, 126, VANILLA, 0);
            const char *dn = es() ? dES[i] : dEN[i];
            text(c, dn, mid - text_w(dn) / 2, base + 4, begun ? INK : MUTED);
            if (today) { rect(c, mid - 9, base + 15, 18, 2, ACCENT); }
            if (!begun) continue;                           // still to come: no bar, no number
            int h = (int)((i64)d->secs * tall / top);
            if (d->secs && h < 2) h = 2;
            if (h) { rect(c, mid - 9, base - h, 18, h, today ? ACCENT : GOOD); hline(c, mid - 9, base - h, 18, LIGHTER(today ? ACCENT : GOOD)); }
            if (!d->secs && d->day < M.s.hist_from) str_copy(b, "-", sizeof b);     // nobody was counting
            else fmt_bar(d->secs, b, sizeof b);
            text(c, b, mid - text_w(b) / 2, base - h - 11, d->secs ? INK : MUTED);
        }
        hline(c, 12, base, APP_W - 24, INK);
        // the total, next to the week before
        fmt_minutes(w.secs / 60, t1, sizeof t1);
        snprintf(b, sizeof b, T("%s de enfoque", "%s of focus"), t1);
        text(c, b, 12, 206, INK);
        week_words(now, &w, b, sizeof b);
        text_wrap(c, b, 12, 219, APP_W - 24, MUTED, 2);
        // what got done, what did not, and the croquetas
        const int n[] = { w.done, w.missed, w.coins };
        const char *lab[] = { w.done == 1 ? T("hecha", "done") : T("hechas", "done"), w.missed == 1 ? T("no hecha", "not done") : T("no hechas", "not done"),
                              w.coins == 1 ? T("croqueta", "croqueta") : "croquetas" };
        for (int i = 0; i < 3; i++) {
            int x = 8 + i * 96;
            box(c, x, 246, 92, 32, CREAM, INK); hline(c, x + 2, 276, 88, SHADOW);
            snprintf(b, sizeof b, "%d", n[i]);
            int nw = text_w(b) + (i == 2 ? 11 : 0), nx = x + (92 - nw) / 2;
            if (i == 2) { croqueta(nx, 253); nx += 11; }
            text(c, b, nx, 252, INK);
            text(c, lab[i], x + (92 - text_w(lab[i])) / 2, 264, MUTED);
        }
    }
    // the streak is today's, whatever week you look at
    draw_icon(spr_icon(IC_HUELLA), 12, 293);
    snprintf(b, sizeof b, M.s.streak == 1 ? T("Racha actual: %d día", "Current streak: %d day") : T("Racha actual: %d días", "Current streak: %d days"), M.s.streak);
    text(c, b, 30, 294, INK);
    snprintf(b, sizeof b, M.s.best_streak == 1 ? T("Mejor racha: %d día", "Best streak: %d day") : T("Mejor racha: %d días", "Best streak: %d days"), M.s.best_streak);
    text(c, b, 30, 307, MUTED);
    text_wrap(c, T("Este resumen se queda en tu computadora.", "This summary stays on your computer."), 12, 362, 180, MUTED, 2);
    corner_cat(w.secs || w.done ? EMO_CONTENTO : EMO_NEUTRAL);
}

bool app_frame(Canvas *c, const Input *in) {
    i64 now = plat_now();
    ui_begin(c, in);
    drag_h = 0;
    paper(c, 0, APP_H);
    if (luna_pending && screen != S_LUNA) { luna_pending = false; go(S_LUNA); }
    if (screen != S_LUNA) konami(in);
    int sc = screen;
    switch (screen) {
    case S_HOME: home(now); break;
    case S_TASK: task_screen(now); break;
    case S_NEW: new_screen(now); break;
    case S_SETTINGS: settings_screen(now); break;
    case S_APPS: apps_screen(); break;
    case S_WITNESS: witness_screen(now); break;
    case S_CAL: cal_screen(now); break;
    case S_EXIT: exit_screen(); break;
    case S_LUNA: luna_screen(); break;
    case S_WELCOME: welcome_screen(now); break;
    case S_PLAN: plan_screen(now); break;
    case S_BLOCK: block_screen(now); break;
    case S_REPEATS: repeats_screen(now); break;
    case S_SHOP: shop_screen(now); break;
    case S_FRIENDS: friends_screen(now); break;
    case S_WEEK: week_screen(now); break;
    }
    (void)sc;
    if (msg[0] && (int32_t)(msg_until - plat_ticks()) > 0) {
        int w = APP_W - 24, h = 0;
        Canvas probe = *c; (void)probe;
        h = 14 + 12 * (text_w(msg) / (w - 16) + 1);
        int y = APP_H - 40 - h;
        box(c, 12, y, w, h, INK, 0);
        text_wrap(c, msg, 20, y + 6, w - 16, CREAM, 4);
    }
    window_buttons();
    // the window's own edge, since the system draws none
    rect(c, 0, 0, APP_W, 1, INK); rect(c, 0, APP_H - 1, APP_W, 1, INK);
    rect(c, 0, 0, 1, APP_H, INK); rect(c, APP_W - 1, 0, 1, APP_H, INK);
    if (ui.edited) changed();
    ui_end();
    return screen == S_LUNA || screen == S_EXIT || (in->mx >= 0 && ui.focus) || job.type || true;
}
bool app_hand_cursor(void) { return ui.hand; }
bool app_drag_ok(int x, int y) { return x >= 0 && x < APP_W && y >= 0 && y < drag_h && !ui.hand; }
void app_debug_screen(int s, int task) { open_task = task; go(s); }
void app_debug_witness(const char *name) { go(S_WITNESS); str_copy(wz.name, name, sizeof wz.name); str_copy(wz.secret, "JBSWY3DPEHPK3PXPJBSWY3DPEHPK3PXP", sizeof wz.secret); wz.stage = 1; }
Model *app_debug_model(void) { return &M; }
void app_debug_welcome(int step) { go(S_WELCOME); wel = step; }
void app_debug_block(int id) { block_load(id, S_SETTINGS); go(S_BLOCK); }
// For the pictures: the new task form filled in, with a plan mode (PLAN_*).
void app_debug_new(const char *title, int kind, int free_, int days, int plan) {
    go(S_NEW); str_copy(nt.title, title, sizeof nt.title);
    nt.kind = kind; nt.free = free_; nt_repeat = days != 0; if (days) nt_days = days;
    np.mode = plan;
}
void app_debug_calendar(const char *ics, i64 now) {
    ncal = ical_events(ics, now, now + 14 * 86400, cal, 80); cal_at = plat_ticks();
    screen = S_CAL; ui.scroll = 0;
}

void app_chosen(int purpose, const char *path) {
    if (!path || !path[0]) return;
    if (purpose == P_APP) {
        AppRef a;
        if (plat_app_from_path(path, &a) && !app_blocks(a.id) && M.s.apps < APPS_MAX) { M.s.app[M.s.apps++] = a; changed(); }
        return;
    }
    str_copy(nt.path, path, sizeof nt.path);
}
bool app_wants_quit(void) {
    if (!app_blocking()) return true;
    exit_then_quit = true; go(S_EXIT); plat_show_main();
    return false;
}

// ---- running -------------------------------------------------------------------------------
static void demo(void) {
    // For the automatic tests: something to block right away.
    model_defaults(&M);
    M.s.apps = 2;
    str_copy(M.s.app[0].id, "notepad.exe", 160); str_copy(M.s.app[0].name, "Notepad", 80);
    str_copy(M.s.app[1].id, "com.apple.TextEdit", 160); str_copy(M.s.app[1].name, "TextEdit", 80);
    M.s.day_start = M.s.day_end = 0;                    // all day
    i64 now = plat_now();
    Task *t = task_add(&M); str_copy(t->title, es() ? "Ensayo de historia" : "History essay", TITLE_MAX);
    t->kind = KIND_DELIVER; t->free = FREE_WITNESS; t->created = now; t->due = now + 3600;
    t = task_add(&M); str_copy(t->title, es() ? "Leer capítulo 4" : "Read chapter 4", TITLE_MAX);
    t->kind = KIND_TIME; t->free = FREE_TIMER; t->minutes = 25; t->created = now; t->due = now;
    M.s.streak = 3; M.s.best_streak = 5;
    const char *who = getenv("NOTMEOW_CAT");
    if (who) M.s.who = atoi(who) % 3;
}
// ---- the browser extension -----------------------------------------------------------
// What the cat is doing goes to navegador.json, for the extension's helper to pass on.
static char bridge_last[4096]; static uint32_t bridge_at;
static void bridge_tick(uint32_t ms, i64 now) {
    if (ms - bridge_at < 1000 && bridge_at) return;
    char js[4096];
    int n = bridge_state(&M, now, es() ? 2 : 1, js, sizeof js);
    if (n <= 0 || n >= (int)sizeof js) return;
    const char *body = strchr(js, ',');                    // everything after the time
    if (body && !strcmp(body, bridge_last) && ms - bridge_at < 10000) return;
    char p[760]; snprintf(p, sizeof p, "%s/" BRIDGE_STATE_FILE, plat_data_dir());
    if (plat_write_file(p, js, (size_t)n)) { snprintf(bridge_last, sizeof bridge_last, "%s", body ? body : ""); bridge_at = ms; }
}
// Has the extension talked to us lately? Its helper leaves extension.txt every 30 seconds.
static bool extension_seen(i64 now) {
    char p[760]; snprintf(p, sizeof p, "%s/" BRIDGE_SEEN_FILE, plat_data_dir());
    bool d; i64 mt, sz;
    return plat_stat(p, &d, &mt, &sz) && now - mt < 90;
}

// ---- a word before the cat comes ---------------------------------------------------------
static uint32_t notice_ms;
static void notice_tick(uint32_t ms, i64 now) {
    if (notice_ms && ms - notice_ms < 5000) return;
    notice_ms = ms ? ms : 1;
    if (!M.s.notice_min) return;
    bool sites = !M.s.apps && extension_seen(now);         // with apps chosen, both answers are the same
    if (!M.s.apps && !sites) return;                       // nothing to cover
    i64 at = notice_due(&M, now, sites);
    if (!at) return;
    M.s.notice_at = at; changed();
    int n = notice_minutes(at, now);
    char title[100];
    if (n < 1) str_copy(title, T("El gato llega en menos de 1 minuto", "The cat comes in less than 1 minute"), sizeof title);
    else snprintf(title, sizeof title, n == 1 ? T("El gato llega en %d minuto", "The cat comes in %d minute") : T("El gato llega en %d minutos", "The cat comes in %d minutes"), n);
    plat_notify(title, sites ? T("Guarda lo que estés haciendo: va a tapar tus páginas.", "Save what you are doing: it will cover your websites.")
                             : T("Guarda lo que estés haciendo: va a tapar tus apps.", "Save what you are doing: it will cover your apps."));
}

void app_init(void) {
    snprintf(save_path, sizeof save_path, "%s/notmeow.txt", plat_data_dir());
    char *txt = plat_read_file(save_path, 0);
    if (txt) { model_read(&M, txt); free(txt); } else model_defaults(&M);
    const char *d = getenv("NOTMEOW_DEMO");
    if (d && d[0] == '1') demo();
    if (M.s.luna && !M.s.luna_seen) luna_pending = true;
    if (!txt) { plat_autostart(M.s.autostart); changed(); }
    if (canvas_ready()) { enqueue(JOB_SELF, 0); }
    last_planner = plat_ticks(); boot_ms = plat_ticks();
    const char *gb = getenv("NOTMEOW_GROUPS");
    str_copy(gbase, gb && gb[0] ? gb : GROUPS_API, sizeof gbase);
    plat_bridge_register();
    go(S_HOME);
    if (!txt && !(d && d[0] == '1')) { wel = 0; go(S_WELCOME); }      // first time: the short guide
}
void app_tick(void) {
    i64 now = plat_now(); uint32_t ms = plat_ticks();
    static int coins_seen = -1;
    if (coins_seen < 0) coins_seen = M.s.coins;
    int before = 0; for (int i = 0; i < M.n; i++) before += M.t[i].state == ST_PENDING;
    tick_rules(&M, now);                                // closes the day that ended, too
    coins_turns(&M, now);
    bool rep = repeats_due(&M, now);                    // files first: one saved in time is done, not replaced
    if (rep || ms - last_local > 10000) {
        last_local = ms;
        for (int i = 0; i < M.n; i++) if (M.t[i].free == FREE_FILE || M.t[i].free == FREE_COMMIT) check_local(&M.t[i], now);
    }
    if (rep && repeat_tick(&M, now)) changed();
    if (canvas_ready()) {
        if (M.s.canvas_import && ms - last_planner > 30 * 60000) { last_planner = ms; enqueue(JOB_PLANNER, 0); }
        if (ms - last_sub_round > 3 * 60000) {
            last_sub_round = ms;
            for (int i = 0; i < M.n; i++) {
                Task *t = &M.t[i];
                if (t->state != ST_PENDING || t->free != FREE_CANVAS) continue;
                if (!t->canvas_assignment) { if (t->path[0]) enqueue(JOB_LOOKUP, t->id); continue; }
                Seen *s = seen_of(t->id);
                // tasks that count now every 3 minutes, the others every 15
                if (task_counts(&M, t, now) || !s || now - s->at > 15 * 60) enqueue(JOB_SUB, t->id);
            }
        }
    }
    if (job.type) {
        HttpResp r;
        if (plat_http_take(job_http, &r)) finish_job(&r);
    }
    start_job();
    int after = 0; for (int i = 0; i < M.n; i++) after += M.t[i].state == ST_PENDING;
    if (after != before) changed();
    if (M.s.coins > coins_seen) {                       // finished something: say what it gave
        char cb[80]; int got = M.s.coins - coins_seen;
        snprintf(cb, sizeof cb, got == 1 ? T("+1 croqueta", "+1 croqueta") : T("+%d croquetas", "+%d croquetas"), got);
        say(cb); changed();
    }
    coins_seen = M.s.coins;
    notice_tick(ms, now);
    // a week ended: say it once, when you can see it and nothing else is being said
    if (screen == S_HOME && plat_main_visible() && !(msg[0] && (int32_t)(msg_until - ms) > 0) && history_news(&M.s, now)) {
        week_news = true; changed();
        say(T("Ya está el resumen de tu semana pasada. Ábrelo arriba, en Semana.", "Last week's summary is ready. Open it up top, in Week."));
    }
    if (dirty && ms - dirty_at > 800) app_save_now();
    bridge_tick(ms, now);
    update_tick(ms, now);
    groups_tick(ms, now);
}

// ---- self tests: run by the CI against a pretend Canvas, through the real network code ----------
static FILE *tlog;
static int fetch(const char *url, const char *bearer, HttpResp *r) {
    int id = plat_http_get(url, bearer);
    if (!id) { r->status = -1; r->body = 0; return -1; }
    uint32_t t0 = plat_ticks();
    while (!plat_http_take(id, r)) { if (plat_ticks() - t0 > 60000) { r->status = -2; r->body = 0; return -2; } plat_sleep(20); }
    return r->status;
}
int app_selftest(const char *base) {
    char p[700]; snprintf(p, sizeof p, "%s/selftest.txt", plat_data_dir());
    tlog = fopen(p, "w"); if (!tlog) return 99;
    int fails = 0;
    struct { const char *token; int want; } subs[] = {
        { "submitted", CV_DONE }, { "unsubmitted", CV_NOT_YET }, { "graded", CV_DONE }, { "late", CV_DONE },
        { "pending_review", CV_DONE }, { "excused", CV_DONE }, { "missing", CV_NOT_YET }, { "bad", CV_BAD_TOKEN },
        { "gone", CV_NOT_FOUND }, { "html", CV_NOT_CANVAS }, { "boom", CV_SERVER }, { "slow", CV_NO_NET },
        { "acentos", CV_NOT_YET },
    };
    char url[600];
    for (size_t i = 0; i < sizeof subs / sizeof *subs; i++) {
        HttpResp r; canvas_url_submission(base, 501, 7001, url, sizeof url);
        fetch(url, subs[i].token, &r);
        int got = canvas_read_submission(r.status, r.body);
        fprintf(tlog, "%s submission %-15s http %d -> %d (want %d)\n", got == subs[i].want ? "ok  " : "FAIL", subs[i].token, r.status, got, subs[i].want);
        fails += got != subs[i].want;
        free(r.body);
    }
    HttpResp r; char name[80] = "";
    canvas_url_self(base, url, sizeof url); fetch(url, "unsubmitted", &r);
    int got = canvas_read_self(r.status, r.body, name, sizeof name);
    fprintf(tlog, "%s self -> %d name %s\n", got == CV_DONE && !strcmp(name, "Daniel") ? "ok  " : "FAIL", got, name);
    fails += !(got == CV_DONE && !strcmp(name, "Daniel")); free(r.body);
    model_defaults(&M); int n;
    canvas_url_planner(base, plat_now(), url, sizeof url); fetch(url, "unsubmitted", &r);
    got = canvas_read_planner(&M, r.status, r.body, iso8601("2026-12-14T12:00:00Z"), &n);
    fprintf(tlog, "%s planner -> %d, %d tasks\n", got == CV_DONE && M.n == 3 ? "ok  " : "FAIL", got, M.n);
    fails += !(got == CV_DONE && M.n == 3); free(r.body);
    snprintf(url, sizeof url, "%s/calendar.ics", base); fetch(url, 0, &r);
    CalEvent ev[64];
    n = r.status == 200 ? ical_events(r.body, time_of(2027, 1, 4, 0, 0, 0), time_of(2027, 1, 18, 0, 0, 0), ev, 64) : -1;
    fprintf(tlog, "%s calendar -> %d events\n", n == 8 ? "ok  " : "FAIL", n);
    fails += n != 8; free(r.body);
    // a new version through the same network code: the pretend GitHub, a redirect and a binary file
    snprintf(url, sizeof url, "%s/update/latest", base); fetch(url, 0, &r);
    char files[300]; snprintf(files, sizeof files, "%s/update/file/", base);
    UpdateInfo u; got = update_read(r.status, r.body, UPDATE_ASSET, NM_VERSION, files, &u); free(r.body);
    bool uok = got == UPD_NEWER && update_installable(&u);
    fprintf(tlog, "%s update -> %d version %s\n", uok ? "ok  " : "FAIL", got, u.version); fails += !uok;
    if (uok) {
        int id = plat_http_download(u.file); uint32_t t0 = plat_ticks();
        while (id && !plat_http_take(id, &r)) { if (plat_ticks() - t0 > 60000) { r.status = -2; r.body = 0; r.len = 0; break; } plat_sleep(20); }
        bool dok = id && r.status == 200 && update_matches(&u, r.body, r.len);
        fprintf(tlog, "%s download -> http %d, %zu bytes\n", dok ? "ok  " : "FAIL", id ? r.status : -1, id ? r.len : 0); fails += !dok;
        if (id) free(r.body);
    }
    fprintf(tlog, "%d failed\n", fails);
    fclose(tlog);
    return fails;
}

int app_update_selftest(const char *base) {
    char p[700]; snprintf(p, sizeof p, "%s/update-selftest.txt", plat_data_dir());
    FILE *f = fopen(p, "w"); if (!f) return 99;
    HttpResp r; char url[600], files[300];
    snprintf(url, sizeof url, "%s/update/latest", base); fetch(url, 0, &r);
    snprintf(files, sizeof files, "%s/update/file/", base);
    UpdateInfo u; int k = update_read(r.status, r.body, UPDATE_ASSET, NM_VERSION, files, &u); free(r.body);
    fprintf(f, "asked: %d, version %s, installable %d\n", k, u.version, update_installable(&u));
    if (k != UPD_NEWER || !update_installable(&u)) { fclose(f); return 1; }
    int id = plat_http_download(u.file); uint32_t t0 = plat_ticks();
    while (!plat_http_take(id, &r)) { if (plat_ticks() - t0 > 60000) { fprintf(f, "no download\n"); fclose(f); return 2; } plat_sleep(20); }
    bool same = r.status == 200 && update_matches(&u, r.body, r.len);
    fprintf(f, "download: http %d, %zu bytes, matches %d\n", r.status, r.len, same);
    fprintf(f, "place ok: %d\n", plat_update_place_ok());
    if (!same || !plat_update_place_ok()) { free(r.body); fclose(f); return 3; }
    bool put = plat_install_update(r.body, r.len);
    fprintf(f, "installed and started: %d\n", put);
    free(r.body); fclose(f);
    return put ? 0 : 4;
}
// The groups through the real network code, against server/dev.mjs (for the CI).
static i64 g_shift;                                   // how far the pretend clock moved
static void g_run(int job) {
    g_enqueue(job);
    uint32_t t0 = plat_ticks();
    while ((gjob || ngq) && plat_ticks() - t0 < 30000) { groups_tick(plat_ticks(), plat_now() + g_shift); plat_sleep(20); }
}
int app_groups_selftest(const char *base) {
    char p[700]; snprintf(p, sizeof p, "%s/groups-selftest.txt", plat_data_dir());
    FILE *f = fopen(p, "w"); if (!f) return 99;
    int fails = 0;
    #define G_CHECK(c, what) do { bool ok_ = (c); fprintf(f, "%s %s\n", ok_ ? "ok  " : "FAIL", what); fails += !ok_; } while (0)
    model_defaults(&M); str_copy(gbase, base, sizeof gbase);
    str_copy(M.s.my_name, "Daniel \"Dani\"", sizeof M.s.my_name); M.s.who = WHO_TRIKI; M.s.streak = 4;
    str_copy(g_new_group, "Ingeniería", sizeof g_new_group);
    g_run(GJ_REGISTER); G_CHECK(strchr(M.s.token, '.') != 0, "register");
    g_run(GJ_CREATE); G_CHECK(strlen(M.s.group_code) == 6 && !strcmp(M.s.group_name, "Ingeniería"), "create group");
    focus_span(&M.s, plat_now() - 7200, plat_now());
    g_run(GJ_HOURS); G_CHECK(M.s.week_sent == 120, "send hours");
    M.s.coins = 60; g_goal_h = 1; g_bet = 30;
    g_run(GJ_BET); G_CHECK(M.s.coins == 30 && M.s.bet_week[0] && M.s.bet == 30, "bet");
    g_run(GJ_BET); G_CHECK(M.s.coins == 30 && g_msg_bad, "bet only once");
    g_run(GJ_VIEW); G_CHECK(gv_ok && gv.n == 1 && gv.f[0].me && gv.f[0].minutes == 120 && gv.f[0].bet == 30 && gv.f[0].who == WHO_TRIKI && !strcmp(gv.f[0].name, "Daniel \"Dani\""), "view");
    M.s.who = WHO_FELIX; g_run(GJ_PROFILE); g_run(GJ_VIEW); G_CHECK(gv_ok && gv.f[0].who == WHO_FELIX, "profile");
    char url[400]; snprintf(url, sizeof url, "%s/test/clock", base);              // ten days later: that week is closed for sure
    int id = plat_http_send("POST", url, 0, "{\"days\":10}"); HttpResp r; uint32_t t0 = plat_ticks();
    while (id && !plat_http_take(id, &r) && plat_ticks() - t0 < 20000) plat_sleep(20);
    if (id) free(r.body);
    char first[10]; str_copy(first, M.s.bet_week, sizeof first);
    g_shift = 10 * 86400; g_bet = 10;                    // a new bet before the first one was collected
    g_run(GJ_BET); g_run(GJ_CLAIM);
    G_CHECK(M.s.coins == 50 && !M.s.owed[0][0] && M.s.bet == 10 && strcmp(M.s.bet_week, first) > 0, "collect the week, with a new bet in");
    g_run(GJ_LEAVE); G_CHECK(!M.s.group_code[0], "leave");
    str_copy(g_code_in, "ZZZZZZ", sizeof g_code_in);
    g_run(GJ_JOIN); G_CHECK(!M.s.group_code[0] && g_msg_bad, "a code that does not exist");
    fprintf(f, "%d failed\n", fails);
    fclose(f);
    return fails;
    #undef G_CHECK
}
void app_updated(void) {
    char p[700]; snprintf(p, sizeof p, "%s/updated.txt", plat_data_dir());
    char t[64]; int n = snprintf(t, sizeof t, "%s\n", NM_VERSION);
    plat_write_file(p, t, (size_t)n);
    char b[160]; snprintf(b, sizeof b, T("Not Meow se actualizó a la %s.", "Not Meow was updated to %s."), NM_VERSION);
    say(b);
}
// For the pictures: a group with some friends in it.
void app_debug_friends(bool in_group) {
    if (!in_group) { M.s.group_code[0] = 0; gv_ok = false; return; }
    str_copy(M.s.token, "0123456789abcdef.0123456789abcdef0123456789abcdef", sizeof M.s.token);
    str_copy(M.s.group_code, "KTRMWQ", sizeof M.s.group_code); str_copy(M.s.group_name, "Ingeniería · 3er semestre", sizeof M.s.group_name);
    memset(&gv, 0, sizeof gv); gv_ok = true; gv.n = 5;
    Friend f[] = { { "Valeska", WHO_PULGA, ACC_MONO, 12, 410, 360, 40, false }, { "Dani", WHO_MISIFUS, ACC_LENTES, 3, 275, 300, 30, true },
                   { "Mateo", WHO_PANPAN, ACC_CORONA, 104, 190, 0, 0, false }, { "Karen", WHO_HIGGS, ACC_BUFANDA, 0, 95, 240, 20, false },
                   { "Naoto", WHO_FELIX, -1, 1, 0, 0, 0, false } };
    memcpy(gv.f, f, sizeof f);
    char wk[10]; iso_week(plat_now(), wk);
    str_copy(M.s.bet_week, wk, sizeof M.s.bet_week); M.s.bet = 30; M.s.bet_goal = 300;
    str_copy(M.s.week, wk, sizeof M.s.week); M.s.week_minutes = 275;
}
// For the pictures: a new version found, in a given state.
void app_debug_update(const char *version, int state, bool now_pressed) {
    memset(&upi, 0, sizeof upi);
    str_copy(upi.version, version, sizeof upi.version);
    str_copy(upi.file, UPDATE_FILES "v0.3.1/" UPDATE_ASSET, sizeof upi.file);
    memset(upi.sha256, 'a', 64); upi.sha256[64] = 0;
    ups = state; up_now = now_pressed;
}
