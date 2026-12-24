// Not Meow on Windows: the main window, the tray icon, and the cat that lies on
// top of the apps you said you would not open while you still have things to do.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../plat.h"
#include "../bridge.h"
#include "../update.h"

#define WM_TRAY (WM_APP + 1)
#define WM_SHOW_MAIN (WM_APP + 2)
#define WM_CHOOSE (WM_APP + 3)
enum { MENU_OPEN = 1, MENU_QUIT };

static HINSTANCE inst;
static HWND main_win, msg_win;
static bool running = true;
static int S = 2;                           // screen pixels per art pixel in the main window
static Canvas art;
static Input in;
static bool tracking, main_dirty = true;
static wchar_t pending_surrogate;

// ---- text -----------------------------------------------------------------------------
static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, 0, 0);
    wchar_t *w = malloc((size_t)(n ? n : 1) * sizeof *w);
    if (!n || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0;
    return w;
}
static void narrow(const wchar_t *w, char *out, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, 0, 0)) out[0] = 0;
}
static void add_text(const char *u8) {
    size_t have = strlen(in.text), add = strlen(u8);
    if (have + add < sizeof in.text) memcpy(in.text + have, u8, add + 1);
}

// ---- small platform pieces -----------------------------------------------------------
uint32_t plat_ticks(void) { return GetTickCount(); }
i64 plat_now(void) { return (i64)time(0); }
void plat_sleep(int ms) { Sleep((DWORD)ms); }
void plat_random(uint8_t *out, int n) {
    if (BCryptGenRandom(0, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        for (int i = 0; i < n; i++) out[i] = (uint8_t)(rand() ^ GetTickCount() >> (i % 8));
}
int plat_ui_lang(void) { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH ? 2 : 1; }

static char data_dir[600];
const char *plat_data_dir(void) {
    if (data_dir[0]) return data_dir;
    wchar_t w[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"NOTMEOW_DIR", w, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        wchar_t *base = 0;
        if (SHGetKnownFolderPath(&FOLDERID_RoamingAppData, 0, 0, &base) == S_OK) {
            swprintf(w, MAX_PATH * 2, L"%ls\\Not Meow", base);
            CoTaskMemFree(base);
        } else wcscpy(w, L".");
    }
    SHCreateDirectoryExW(0, w, 0);
    narrow(w, data_dir, sizeof data_dir);
    for (char *p = data_dir; *p; p++) if (*p == '\\') *p = '/';
    return data_dir;
}

static wchar_t *wpath(const char *p) {
    wchar_t *w = wide(p);
    for (wchar_t *q = w; *q; q++) if (*q == L'/') *q = L'\\';
    return w;
}
char *plat_read_file(const char *path, size_t *len) {
    wchar_t *w = wpath(path);
    FILE *f = _wfopen(w, L"rb"); free(w);
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0 || n > 64 * 1024 * 1024) { fclose(f); return 0; }
    char *b = malloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, f); fclose(f);
    b[got] = 0;
    if (len) *len = got;
    return b;
}
bool plat_write_file(const char *path, const char *data, size_t len) {
    wchar_t *w = wpath(path), tmp[MAX_PATH * 2];
    swprintf(tmp, MAX_PATH * 2, L"%ls.new", w);
    FILE *f = _wfopen(tmp, L"wb");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f) ok = fclose(f) == 0 && ok;
    if (ok) ok = MoveFileExW(tmp, w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    free(w);
    return ok;
}
static i64 filetime_unix(FILETIME ft) {
    ULARGE_INTEGER u = { .LowPart = ft.dwLowDateTime, .HighPart = ft.dwHighDateTime };
    return (i64)(u.QuadPart / 10000000ULL) - 11644473600LL;
}
bool plat_stat(const char *path, bool *is_dir, i64 *mtime, i64 *size) {
    wchar_t *w = wpath(path);
    WIN32_FILE_ATTRIBUTE_DATA a;
    bool ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a) != 0;
    free(w);
    if (!ok) return false;
    if (is_dir) *is_dir = (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (mtime) *mtime = filetime_unix(a.ftLastWriteTime);
    if (size) *size = ((i64)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    return true;
}
void plat_open_url(const char *url) {
    if (strncmp(url, "https://", 8) && strncmp(url, "http://", 7)) return;
    wchar_t *w = wide(url);
    ShellExecuteW(0, L"open", w, 0, 0, SW_SHOWNORMAL);
    free(w);
}
const char *plat_browser(void) {
    static char out[16]; static bool done;
    if (done) return out;
    done = true;
    wchar_t id[128]; DWORD n = sizeof id;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice",
                     L"ProgId", RRF_RT_REG_SZ, 0, id, &n) != ERROR_SUCCESS) return out;
    static const struct { const wchar_t *prog; const char *name; } map[] = {
        { L"ChromeHTML", "chrome" }, { L"MSEdgeHTM", "edge" }, { L"BraveHTML", "brave" }, { L"BraveBHTML", "brave" },
        { L"FirefoxURL", "firefox" }, { L"FirefoxHTML", "firefox" }, { L"Opera", "opera" }, { L"VivaldiHTM", "vivaldi" }, { L"ArcHTML", "arc" },
    };
    for (size_t i = 0; i < sizeof map / sizeof *map; i++)
        if (!_wcsnicmp(id, map[i].prog, wcslen(map[i].prog))) { snprintf(out, sizeof out, "%s", map[i].name); break; }
    return out;
}
char *plat_clipboard(void) {
    char *out = 0;
    if (!OpenClipboard(main_win)) return 0;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *w = h ? GlobalLock(h) : 0;
    if (w) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, 0, 0, 0, 0);
        if (n > 0) { out = malloc((size_t)n); WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, 0, 0); }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return out;
}

#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
void plat_autostart(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) {
        wchar_t exe[MAX_PATH], cmd[MAX_PATH + 20];
        GetModuleFileNameW(0, exe, MAX_PATH);
        swprintf(cmd, MAX_PATH + 20, L"\"%ls\" --login", exe);
        RegSetValueExW(k, L"Not Meow", 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    } else RegDeleteValueW(k, L"Not Meow");
    RegCloseKey(k);
}

// ---- which program a window belongs to ---------------------------------------------------
static void exe_id(const wchar_t *full, char *id, int cap) {
    const wchar_t *b = wcsrchr(full, L'\\'); b = b ? b + 1 : full;
    narrow(b, id, cap);
    for (char *p = id; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
}
// The name people know a program by: its description, or its file name without .exe.
static void exe_name(const wchar_t *full, char *name, int cap) {
    name[0] = 0;
    DWORD hnd, n = GetFileVersionInfoSizeW(full, &hnd);
    if (n) {
        void *v = malloc(n);
        struct { WORD lang, cp; } *tr; UINT trn;
        if (GetFileVersionInfoW(full, 0, n, v) && VerQueryValueW(v, L"\\VarFileInfo\\Translation", (void **)&tr, &trn) && trn >= 4) {
            wchar_t q[64]; wchar_t *s; UINT sn;
            swprintf(q, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr[0].lang, tr[0].cp);
            if (VerQueryValueW(v, q, (void **)&s, &sn) && sn > 1 && s[0]) narrow(s, name, cap);
        }
        free(v);
    }
    if (!name[0]) {
        const wchar_t *b = wcsrchr(full, L'\\'); b = b ? b + 1 : full;
        narrow(b, name, cap);
        char *dot = strrchr(name, '.'); if (dot && !_stricmp(dot, ".exe")) *dot = 0;
        if (name[0] >= 'a' && name[0] <= 'z') name[0] -= 32;
    }
}
static struct { DWORD pid; DWORD at; char id[160]; } pids[64];
static const char *window_app(HWND h) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (!pid) return "";
    DWORD now = GetTickCount();
    int slot = (int)(pid % 64);
    if (pids[slot].pid == pid && now - pids[slot].at < 30000) return pids[slot].id;
    pids[slot].pid = pid; pids[slot].at = now; pids[slot].id[0] = 0;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) {
        wchar_t full[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(p, 0, full, &n)) exe_id(full, pids[slot].id, sizeof pids[slot].id);
        CloseHandle(p);
    }
    return pids[slot].id;
}
static char self_id[160];
const char *plat_self_id(void) {
    if (!self_id[0]) { wchar_t exe[MAX_PATH]; GetModuleFileNameW(0, exe, MAX_PATH); exe_id(exe, self_id, sizeof self_id); }
    return self_id;
}
bool plat_app_from_path(const char *path, AppRef *out) {
    wchar_t *w = wpath(path);
    size_t n = wcslen(w);
    bool ok = n > 4 && !_wcsicmp(w + n - 4, L".exe");
    if (ok) { exe_id(w, out->id, sizeof out->id); exe_name(w, out->name, sizeof out->name); }
    free(w);
    return ok;
}

static bool ours(HWND h);
static bool cloaked(HWND h) {
    int c = 0;
    return DwmGetWindowAttribute(h, 14 /* DWMWA_CLOAKED */, &c, sizeof c) == S_OK && c;
}
// Windows we never cover and never offer: the desktop, the taskbar, and hosts that
// stand for many different apps at once.
static bool shell_app(const char *id) {
    static const char *skip[] = { "explorer.exe", "applicationframehost.exe", "searchhost.exe", "startmenuexperiencehost.exe",
                                  "shellexperiencehost.exe", "textinputhost.exe", "lockapp.exe", "dwm.exe", "systemsettings.exe" };
    for (size_t i = 0; i < sizeof skip / sizeof *skip; i++) if (!strcmp(id, skip[i])) return true;
    return false;
}
static bool real_window(HWND h) {
    if (!IsWindowVisible(h) || IsIconic(h) || ours(h) || cloaked(h)) return false;
    if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"#32768") || !wcscmp(cls, L"tooltips_class32") || !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") ||
        !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return false;
    RECT r; GetWindowRect(h, &r);
    return r.right - r.left >= 120 && r.bottom - r.top >= 80;
}

typedef struct { AppRef *out; int n, cap; } AppList;
static BOOL CALLBACK list_one(HWND h, LPARAM lp) {
    AppList *l = (AppList *)lp;
    if (l->n >= l->cap || !real_window(h) || GetWindow(h, GW_OWNER) || GetWindowTextLengthW(h) == 0) return TRUE;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return TRUE;
    wchar_t full[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
    if (QueryFullProcessImageNameW(p, 0, full, &n)) {
        AppRef a; exe_id(full, a.id, sizeof a.id);
        bool dup = shell_app(a.id) || !strcmp(a.id, plat_self_id());
        for (int i = 0; i < l->n && !dup; i++) dup = !strcmp(l->out[i].id, a.id);
        if (!dup) { exe_name(full, a.name, sizeof a.name); l->out[l->n++] = a; }
    }
    CloseHandle(p);
    return TRUE;
}
int plat_running_apps(AppRef *out, int cap) {
    AppList l = { out, 0, cap };
    EnumWindows(list_one, (LPARAM)&l);
    return l.n;
}

// ---- asking the network -------------------------------------------------------------------
// One thread per request; WinHTTP with a 20 second limit on each step.
typedef struct { int id; bool used, done, file; char *url, *bearer, *body; char method[8]; HttpResp r; } Req;
static Req reqs[8];
static CRITICAL_SECTION req_lock;
static int next_req = 1;

static DWORD WINAPI http_thread(void *arg) {
    Req *q = arg;
    int status = 0; char *body = 0; size_t blen = 0;
    wchar_t *url = wide(q->url);
    URL_COMPONENTS uc = { sizeof uc };
    wchar_t host[256], path[2048];
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    wchar_t extra[1024]; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 1024;
    HINTERNET s = 0, c = 0, r = 0;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) goto out;
    wcsncat(path, extra, 2047 - wcslen(path));
    s = WinHttpOpen(L"NotMeow/" L"" NM_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"NotMeow/" L"" NM_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) goto out;
    WinHttpSetTimeouts(s, 20000, 20000, 20000, 20000);
    c = WinHttpConnect(s, host, uc.nPort, 0);
    if (!c) goto out;
    wchar_t verb[8]; MultiByteToWideChar(CP_UTF8, 0, q->method[0] ? q->method : "GET", -1, verb, 8);
    r = WinHttpOpenRequest(c, verb, path, 0, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r) goto out;
    wchar_t hdr[1400];
    wcscpy(hdr, q->file ? L"Accept: application/octet-stream\r\n" : L"Accept: application/json\r\n");
    if (q->bearer && q->bearer[0]) {
        wchar_t *b = wide(q->bearer);
        size_t used = wcslen(hdr);
        swprintf(hdr + used, 1400 - used, L"Authorization: Bearer %ls\r\n", b);
        free(b);
    }
    if (q->body) { size_t used = wcslen(hdr); swprintf(hdr + used, 1400 - used, L"Content-Type: application/json\r\n"); }
    DWORD blen0 = q->body ? (DWORD)strlen(q->body) : 0;
    if (!WinHttpSendRequest(r, hdr, (DWORD)-1L, q->body ? (void *)q->body : WINHTTP_NO_REQUEST_DATA, blen0, blen0, 0) || !WinHttpReceiveResponse(r, 0)) goto out;
    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(r, &avail)) { free(body); body = 0; code = 0; break; }
        if (!avail) break;
        if (blen + avail > 16 * 1024 * 1024) { free(body); body = 0; code = 0; break; }
        body = realloc(body, blen + avail + 1);
        DWORD got = 0;
        if (!WinHttpReadData(r, body + blen, avail, &got)) { free(body); body = 0; code = 0; break; }
        blen += got;
    }
    if (body) body[blen] = 0;
    else if (code) { body = calloc(1, 1); blen = 0; }
    status = (int)code;
out:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    free(url);
    EnterCriticalSection(&req_lock);
    q->r.status = status; q->r.body = body; q->r.len = body ? blen : 0; q->done = true;
    LeaveCriticalSection(&req_lock);
    return 0;
}
static int http_start2(const char *method, const char *url, const char *bearer, const char *body, bool file) {
    EnterCriticalSection(&req_lock);
    Req *q = 0;
    for (int i = 0; i < 8 && !q; i++) if (!reqs[i].used) q = &reqs[i];
    if (q) {
        memset(q, 0, sizeof *q); q->used = true; q->file = file; q->id = next_req++; q->url = _strdup(url); q->bearer = bearer ? _strdup(bearer) : 0;
        q->body = body ? _strdup(body) : 0; snprintf(q->method, sizeof q->method, "%s", method ? method : "GET");
    }
    LeaveCriticalSection(&req_lock);
    if (!q) return 0;
    HANDLE t = CreateThread(0, 0, http_thread, q, 0, 0);
    if (!t) { EnterCriticalSection(&req_lock); free(q->url); free(q->bearer); free(q->body); q->used = false; LeaveCriticalSection(&req_lock); return 0; }
    CloseHandle(t);
    return q->id;
}
int plat_http_get(const char *url, const char *bearer) { return http_start2("GET", url, bearer, 0, false); }
int plat_http_download(const char *url) { return http_start2("GET", url, 0, 0, true); }
int plat_http_send(const char *method, const char *url, const char *bearer, const char *body) { return http_start2(method, url, bearer, body, false); }
bool plat_http_take(int id, HttpResp *out) {
    bool got = false;
    EnterCriticalSection(&req_lock);
    for (int i = 0; i < 8; i++) if (reqs[i].used && reqs[i].id == id && reqs[i].done) {
        *out = reqs[i].r; free(reqs[i].url); free(reqs[i].body);
        if (reqs[i].bearer) { SecureZeroMemory(reqs[i].bearer, strlen(reqs[i].bearer)); free(reqs[i].bearer); }
        reqs[i].used = false; got = true;
    }
    LeaveCriticalSection(&req_lock);
    return got;
}

// ---- choosing a file or folder ---------------------------------------------------------------
static int choose_purpose; static bool choose_folder;
void plat_choose_path(int purpose, bool folder) { choose_purpose = purpose; choose_folder = folder; PostMessageW(msg_win, WM_CHOOSE, 0, 0); }
static void choose_now(void) {
    IFileOpenDialog *d = 0; char out[2048] = "";
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, 0, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) return;
    FILEOPENDIALOGOPTIONS o = 0; IFileOpenDialog_GetOptions(d, &o);
    o |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
    if (choose_folder) o |= FOS_PICKFOLDERS;
    IFileOpenDialog_SetOptions(d, o);
    if (choose_purpose == 3) {                                   // P_APP in app.c: only programs
        COMDLG_FILTERSPEC f[] = { { L"Programs", L"*.exe" } };
        IFileOpenDialog_SetFileTypes(d, 1, f);
    }
    if (SUCCEEDED(IFileOpenDialog_Show(d, main_win))) {
        IShellItem *it = 0;
        if (SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) {
            wchar_t *p = 0;
            if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) { narrow(p, out, sizeof out); CoTaskMemFree(p); }
            IShellItem_Release(it);
        }
    }
    IFileOpenDialog_Release(d);
    for (char *p = out; *p; p++) if (*p == '\\') *p = '/';
    if (out[0]) { app_chosen(choose_purpose, out); main_dirty = true; }
}

// ---- the main window ------------------------------------------------------------------------
static int pick_scale(HWND h) {
    UINT dpi = h ? GetDpiForWindow(h) : 96;
    MONITORINFO mi = { sizeof mi };
    POINT pt; GetCursorPos(&pt);
    GetMonitorInfoW(h ? MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int room = (mi.rcWork.bottom - mi.rcWork.top) - (int)(60 * dpi / 96);
    int cap = (int)((2 * dpi + 48) / 96); if (cap < 1) cap = 1;
    int s = cap;
    while (s > 1 && APP_H * s > room) s--;
    return s;
}
static void size_main(bool center) {
    S = pick_scale(main_win);
    RECT r = { 0, 0, APP_W * S, APP_H * S };
    DWORD st = (DWORD)GetWindowLongW(main_win, GWL_STYLE);
    AdjustWindowRectExForDpi(&r, st, FALSE, 0, GetDpiForWindow(main_win));
    int w = r.right - r.left, h = r.bottom - r.top;
    if (center) {
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoW(MonitorFromWindow(main_win, MONITOR_DEFAULTTONEAREST), &mi);
        int x = (mi.rcWork.left + mi.rcWork.right - w) / 2, y = (mi.rcWork.top + mi.rcWork.bottom - h) / 2;
        SetWindowPos(main_win, 0, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    } else SetWindowPos(main_win, 0, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
}
void plat_hide_main(void) { ShowWindow(main_win, SW_HIDE); app_save_now(); }
void plat_minimize_main(void) { ShowWindow(main_win, SW_MINIMIZE); }
void plat_show_main(void) {
    if (!IsWindowVisible(main_win)) { size_main(true); ShowWindow(main_win, SW_SHOW); }
    if (IsIconic(main_win)) ShowWindow(main_win, SW_RESTORE);
    SetForegroundWindow(main_win);
    main_dirty = true;
}
void plat_quit(void) { running = false; }
bool plat_main_visible(void) { return IsWindowVisible(main_win) && !IsIconic(main_win); }

// ---- new versions ---------------------------------------------------------------------------
// A running program can be renamed but not overwritten: this one becomes NotMeow.exe.old,
// the new one takes its name, starts, waits for this one to close, and deletes the old file.
static bool self_path(wchar_t *exe, wchar_t *old, wchar_t *neu) {
    DWORD n = GetModuleFileNameW(0, exe, MAX_PATH);
    if (!n || n >= MAX_PATH - 8) return false;
    swprintf(old, MAX_PATH, L"%ls.old", exe); swprintf(neu, MAX_PATH, L"%ls.new", exe);
    return true;
}
bool plat_update_place_ok(void) {
    wchar_t exe[MAX_PATH], old[MAX_PATH], neu[MAX_PATH], probe[MAX_PATH];
    if (!self_path(exe, old, neu)) return false;
    swprintf(probe, MAX_PATH, L"%ls.probe", exe);
    HANDLE f = CreateFileW(probe, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    CloseHandle(f);
    return true;
}
bool plat_install_update(const char *data, size_t len) {
    wchar_t exe[MAX_PATH], old[MAX_PATH], neu[MAX_PATH];
    if (!data || len < 1024 || data[0] != 'M' || data[1] != 'Z' || !self_path(exe, old, neu)) return false;
    HANDLE f = CreateFileW(neu, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0; BOOL ok = WriteFile(f, data, (DWORD)len, &put, 0) && put == len;
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    if (!ok) { DeleteFileW(neu); return false; }
    DeleteFileW(old);
    if (!MoveFileExW(exe, old, MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(neu); return false; }
    if (!MoveFileExW(neu, exe, MOVEFILE_REPLACE_EXISTING)) { MoveFileExW(old, exe, MOVEFILE_REPLACE_EXISTING); DeleteFileW(neu); return false; }
    wchar_t cmd[MAX_PATH + 64];
    swprintf(cmd, MAX_PATH + 64, L"\"%ls\" --updated %lu%ls", exe, GetCurrentProcessId(), IsWindowVisible(main_win) ? L" --show" : L"");
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {      // put the old one back
        MoveFileExW(exe, neu, MOVEFILE_REPLACE_EXISTING); MoveFileExW(old, exe, MOVEFILE_REPLACE_EXISTING); DeleteFileW(neu);
        return false;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}
// Started by the old version: wait for it to close, then clear what it left.
static void after_update(DWORD old_pid) {
    HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, old_pid);
    if (p) { WaitForSingleObject(p, 20000); CloseHandle(p); }
    wchar_t exe[MAX_PATH], old[MAX_PATH], neu[MAX_PATH];
    if (!self_path(exe, old, neu)) return;
    for (int i = 0; i < 20 && GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(old); i++) Sleep(250);
}

static void paint_main(HDC dc) {
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), art.w, -art.h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, art.w * S, art.h * S, 0, 0, art.w, art.h, art.px, &bi, DIB_RGB_COLORS, SRCCOPY);
}
static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint_main(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_CLOSE: plat_hide_main(); return 0;
    case WM_DPICHANGED: {
        RECT *r = (RECT *)lp;
        SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        size_main(false); main_dirty = true; return 0;
    }
    case WM_MOUSEMOVE:
        in.mx = GET_X_LPARAM(lp) / S; in.my = GET_Y_LPARAM(lp) / S; main_dirty = true;
        if (!tracking) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); tracking = true; }
        return 0;
    case WM_MOUSELEAVE: tracking = false; if (!in.down) in.mx = in.my = -1; main_dirty = true; return 0;
    case WM_LBUTTONDOWN:
        in.mx = GET_X_LPARAM(lp) / S; in.my = GET_Y_LPARAM(lp) / S; main_dirty = true;
        if (app_drag_ok(in.mx, in.my)) {            // the empty band on top moves the window, like a title bar
            ReleaseCapture(); SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }
        SetCapture(h); in.down = in.pressed = true;
        return 0;
    case WM_LBUTTONUP: ReleaseCapture(); in.down = false; main_dirty = true; return 0;
    case WM_MOUSEWHEEL: {          // 120 a notch is 40 pixels; touchpads send small steps, so keep the rest
        static int rest; rest += GET_WHEEL_DELTA_WPARAM(wp); in.wheel += rest / 3; rest %= 3; main_dirty = true; return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_UP) in.key = KEY_UP;
        else if (wp == VK_DOWN) in.key = KEY_DOWN;
        else if (wp == VK_LEFT) in.key = KEY_LEFT;
        else if (wp == VK_RIGHT) in.key = KEY_RIGHT;
        main_dirty = true;
        return 0;
    case WM_CHAR: {
        wchar_t ch = (wchar_t)wp;
        main_dirty = true;
        if (ch == 8) { in.key = KEY_BACK; return 0; }
        if (ch == 13) { in.key = KEY_ENTER; return 0; }
        if (ch == 9) { in.key = KEY_TAB; return 0; }
        if (ch == 27) { in.key = KEY_ESC; return 0; }
        if (ch == 22) {                                        // Ctrl+V
            char *c = plat_clipboard();
            if (c) {
                for (char *p = c; *p; p++) if (*p == '\r' || *p == '\n' || *p == '\t') *p = ' ';
                add_text(c); free(c);
            }
            return 0;
        }
        if (ch < 32) return 0;
        if (ch >= 0xD800 && ch < 0xDC00) { pending_surrogate = ch; return 0; }
        wchar_t w[3] = { ch, 0, 0 };
        if (ch >= 0xDC00 && ch < 0xE000) { if (!pending_surrogate) return 0; w[0] = pending_surrogate; w[1] = ch; pending_surrogate = 0; }
        char u8[8]; narrow(w, u8, sizeof u8); add_text(u8);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(0, app_hand_cursor() ? IDC_HAND : IDC_ARROW)); return TRUE; }
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void frame_main(void) {
    if (!IsWindowVisible(main_win) || IsIconic(main_win)) return;
    app_frame(&art, &in);
    in.pressed = false; in.wheel = 0; in.key = 0; in.text[0] = 0;
    HDC dc = GetDC(main_win); paint_main(dc); ReleaseDC(main_win, dc);
    main_dirty = false;
}

// ---- the cat on blocked windows ------------------------------------------------------------
// Each covered window gets a veil (a dim sheet with a note in the middle) and the
// cat lying on its top edge, both kept just above it in the stacking order.
// The veil leaves the window's title bar uncovered, so you can still move it,
// resize it, minimize it or close it. Only what is inside stays hidden.
typedef struct {
    HWND target, veil, cat;
    bool used, seen, veil_up;
    Cat k;
    RECT at;                      // where the target was last time
    int cs;                       // the cat's scale
    HDC dc; HBITMAP bmp; u32 *bits;
    int cat_x, cat_y;
    int gap;                      // how much of the top the veil leaves free
} Cover;
#define COVERS 24
static Cover cover[COVERS];
static Canvas cat_art, card_art;
static HWINEVENTHOOK hook_fg, hook_move;
static NOTIFYICONDATAW tray;

static bool ours(HWND h) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    return pid == GetCurrentProcessId();
}
static Cover *cover_of(HWND target) {
    for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].target == target) return &cover[i];
    return 0;
}
static bool visible_rect(HWND h, RECT *r) {
    if (DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, r, sizeof *r) == S_OK) return true;
    return GetWindowRect(h, r) != 0;
}
static int scale_for(HWND h) {
    int s = (int)((2 * GetDpiForWindow(h) + 48) / 96);
    return s < 1 ? 1 : s;
}

// The veil's cloth: the outline colour (contorno) with a faint grid of darker dots (sombra), in art pixels.
static HBRUSH cloth_for(int s) {
    static HBRUSH made[5];
    if (s < 1) s = 1;
    if (s > 4) s = 4;
    if (made[s]) return made[s];
    int n = 6 * s;
    struct { BITMAPINFOHEADER h; DWORD px[24 * 24]; } dib = { { sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { 0 } };
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        int ax = x / s, ay = y / s;
        bool dot = (ay == 0 && ax == 0) || (ay == 3 && ax == 3);
        dib.px[y * n + x] = dot ? 0x34283A : 0x543A42;   // sombra dots on contorno
    }
    made[s] = CreateDIBPatternBrushPt(&dib, DIB_RGB_COLORS);
    return made[s];
}
static LRESULT CALLBACK veil_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Cover *c = (Cover *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT r; GetClientRect(h, &r);
        HBRUSH b = cloth_for(c ? c->cs : 2);
        if (b) FillRect(dc, &r, b);
        else { b = CreateSolidBrush(RGB(0x54, 0x3A, 0x42)); FillRect(dc, &r, b); DeleteObject(b); }   // INK
        int s = c ? c->cs : 2;
        while (s > 1 && (CARD_W * s > r.right - 16 || CARD_H * s > r.bottom - 16)) s--;
        if (CARD_W * s <= r.right && CARD_H * s <= r.bottom) {
            app_card(&card_art);
            for (int i = 0; i < CARD_W * CARD_H; i++) if (!(card_art.px[i] >> 24)) card_art.px[i] = INK;
            BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), CARD_W, -CARD_H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
            SetStretchBltMode(dc, COLORONCOLOR);
            StretchDIBits(dc, (r.right - CARD_W * s) / 2, (r.bottom - CARD_H * s) / 2, CARD_W * s, CARD_H * s, 0, 0, CARD_W, CARD_H, card_art.px, &bi, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if (c) cat_poke(&c->k, GetTickCount());
        app_poked();
        return 0;
    case WM_MOUSEACTIVATE: return MA_ACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursor(0, IDC_HAND)); return TRUE;
    // Alt+F4 or minimizing while the veil has the keyboard acts on the covered window
    case WM_CLOSE: if (c) PostMessageW(c->target, WM_SYSCOMMAND, SC_CLOSE, 0); return 0;
    case WM_SYSKEYDOWN: if (wp == VK_F4) { if (c) PostMessageW(c->target, WM_SYSCOMMAND, SC_CLOSE, 0); return 0; } break;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_CLOSE) { if (c) PostMessageW(c->target, WM_SYSCOMMAND, SC_CLOSE, 0); return 0; }
        if ((wp & 0xFFF0) == SC_MINIMIZE) { if (c) ShowWindowAsync(c->target, SW_MINIMIZE); return 0; }
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static LRESULT CALLBACK cat_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Cover *c = (Cover *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if (c) cat_poke(&c->k, GetTickCount());
        app_poked();
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursor(0, IDC_HAND)); return TRUE;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void cover_place(Cover *c, bool force) {
    RECT r;
    if (!visible_rect(c->target, &r)) return;
    int w = r.right - r.left, h = r.bottom - r.top;
    bool moved = force || memcmp(&r, &c->at, sizeof r);
    c->at = r;
    // the title bar stays free: where the window's own content starts, and at least
    // the height of a title bar, for apps that draw their own (Chrome, Discord, Spotify)
    UINT dpi = GetDpiForWindow(c->target); if (!dpi) dpi = 96;
    int gap = MulDiv(34, (int)dpi, 96);
    RECT cr; POINT o = { 0, 0 };
    if (GetClientRect(c->target, &cr) && ClientToScreen(c->target, &o) && o.y - r.top > gap && o.y - r.top < h / 3) gap = o.y - r.top;
    if (gap > h / 3) gap = h / 3;
    if (gap != c->gap) { c->gap = gap; moved = true; }
    // the cat: on the top edge, two thirds of the way across, or just inside if the edge is off screen,
    // and never on the minimize, maximize and close buttons at the right
    int cw = CAT_W * c->cs, edge = CAT_EDGE * c->cs;
    int buttons = MulDiv(150, (int)dpi, 96);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoW(MonitorFromWindow(c->target, MONITOR_DEFAULTTONEAREST), &mi);
    int line = r.top;
    if (line - edge < mi.rcWork.top) line = mi.rcWork.top + edge;
    int x = r.left + w * 2 / 3 - cw / 2;
    if (x + cw > r.right - buttons) x = r.right - buttons - cw;
    if (x < r.left) x = r.left;
    c->cat_x = x; c->cat_y = line - edge;
    // keep the order: cat, veil, target
    if (c->veil_up && (moved || GetWindow(c->target, GW_HWNDPREV) != c->veil || GetWindow(c->veil, GW_HWNDPREV) != c->cat)) {
        HWND prev = GetWindow(c->target, GW_HWNDPREV);
        while (prev && (prev == c->veil || prev == c->cat)) prev = GetWindow(prev, GW_HWNDPREV);
        bool top = (GetWindowLongW(c->target, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        HWND after = prev ? prev : top ? HWND_TOPMOST : HWND_TOP;
        if (prev && !top && (GetWindowLongW(prev, GWL_EXSTYLE) & WS_EX_TOPMOST)) after = HWND_TOP;
        SetWindowPos(c->cat, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(c->veil, c->cat, r.left, r.top + c->gap, w, h - c->gap, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (moved) InvalidateRect(c->veil, 0, FALSE);
    }
}
static void cover_draw_cat(Cover *c) {
    int cw = CAT_W * c->cs, ch = CAT_H * c->cs;
    cat_draw(&cat_art, &c->k);
    for (int y = 0; y < ch; y++) {
        const u32 *src = cat_art.px + (y / c->cs) * CAT_W;
        u32 *dst = c->bits + y * cw;
        for (int x = 0; x < cw; x++) {
            u32 v = src[x / c->cs], a = v >> 24;
            if (a == 255 || !a) dst[x] = a ? v : 0;
            else dst[x] = a << 24 | (((v >> 16 & 255) * a / 255) << 16) | (((v >> 8 & 255) * a / 255) << 8) | ((v & 255) * a / 255);
        }
    }
    POINT at = { c->cat_x, c->cat_y }, zero = { 0, 0 }; SIZE sz = { cw, ch };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(c->cat, 0, &at, &sz, c->dc, &zero, 0, &bf, ULW_ALPHA);
    if (!IsWindowVisible(c->cat)) ShowWindow(c->cat, SW_SHOWNOACTIVATE);
}
static void cover_new(HWND target) {
    Cover *c = 0;
    for (int i = 0; i < COVERS && !c; i++) if (!cover[i].used) c = &cover[i];
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->used = c->seen = c->veil_up = true; c->target = target; c->cs = scale_for(target);
    c->veil = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"NotMeowVeil", L"Not Meow", WS_POPUP, 0, 0, 1, 1, 0, 0, inst, 0);
    c->cat = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"NotMeowCat", L"", WS_POPUP, 0, 0, 1, 1, 0, 0, inst, 0);
    SetWindowLongPtrW(c->veil, GWLP_USERDATA, (LONG_PTR)c);
    SetWindowLongPtrW(c->cat, GWLP_USERDATA, (LONG_PTR)c);
    SetLayeredWindowAttributes(c->veil, 0, 238, LWA_ALPHA);
    c->dc = CreateCompatibleDC(0);
    int cw = CAT_W * c->cs, ch = CAT_H * c->cs;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), cw, -ch, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    c->bmp = CreateDIBSection(c->dc, &bi, DIB_RGB_COLORS, (void **)&c->bits, 0, 0);
    SelectObject(c->dc, c->bmp);
    cat_start(&c->k, GetTickCount());
    cover_place(c, true);
    cover_draw_cat(c);
}
static void cover_free(Cover *c) {
    DestroyWindow(c->veil); DestroyWindow(c->cat);
    DeleteDC(c->dc); DeleteObject(c->bmp);
    c->used = false;
}
static void cover_end(Cover *c, bool at_once) {
    if (c->veil_up) { ShowWindow(c->veil, SW_HIDE); c->veil_up = false; }
    if (at_once) { cover_free(c); return; }
    cat_leave(&c->k, GetTickCount());
}

// Take the keyboard away from a covered window that just came to the front.
// Not while a mouse button is down: you may be dragging the title bar, resizing,
// or pressing minimize or close, and that should finish first.
static bool mouse_held(void) {
    return (GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000;
}
static void take_focus(Cover *c) {
    HWND fg = GetForegroundWindow();
    if (fg != c->target || mouse_held()) return;
    DWORD them = GetWindowThreadProcessId(fg, 0), me = GetCurrentThreadId();
    bool joined = them != me && AttachThreadInput(me, them, TRUE);
    SetForegroundWindow(c->veil);
    SetFocus(c->veil);
    if (joined) AttachThreadInput(me, them, FALSE);
    if (GetForegroundWindow() != c->veil) {                 // the system said no: the Alt key trick
        INPUT k[2] = { { .type = INPUT_KEYBOARD, .ki = { .wVk = VK_MENU } }, { .type = INPUT_KEYBOARD, .ki = { .wVk = VK_MENU, .dwFlags = KEYEVENTF_KEYUP } } };
        SendInput(1, &k[0], sizeof(INPUT));
        SetForegroundWindow(c->veil);
        SendInput(1, &k[1], sizeof(INPUT));
    }
    cover_place(c, true);                                    // coming to the front put the veil over the cat
}

static bool blocking_now;
static BOOL CALLBACK scan_one(HWND h, LPARAM lp) {
    (void)lp;
    if (!real_window(h)) return TRUE;
    if (GetWindow(h, GW_OWNER)) return TRUE;                 // dialogs, like "save before closing?", stay usable
    const char *id = window_app(h);
    if (!id[0] || shell_app(id) || !app_blocks(id)) return TRUE;
    Cover *c = cover_of(h);
    if (c && !c->veil_up) return TRUE;                       // leaving; a new cover comes next time
    if (c) c->seen = true; else cover_new(h);
    return TRUE;
}
static bool in_scan;
static void scan(void) {
    if (in_scan) return;
    in_scan = true;
    blocking_now = app_blocking();
    for (int i = 0; i < COVERS; i++) cover[i].seen = false;
    if (blocking_now) EnumWindows(scan_one, 0);
    for (int i = 0; i < COVERS; i++) {
        Cover *c = &cover[i];
        if (!c->used || !c->veil_up) continue;
        if (!c->seen) {
            bool gone = !IsWindow(c->target) || IsIconic(c->target) || !IsWindowVisible(c->target);
            cover_end(c, gone);
            continue;
        }
        cover_place(c, false);
        take_focus(c);
    }
    static DWORD last_card;                                  // the note changes when tasks do
    if (GetTickCount() - last_card > 5000) {
        last_card = GetTickCount();
        for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].veil_up) InvalidateRect(cover[i].veil, 0, FALSE);
    }
    // the tray tip says how things stand
    int n = 0; for (int i = 0; i < COVERS; i++) n += cover[i].used && cover[i].veil_up;
    static int was = -1; static bool was_b;
    if (n != was || blocking_now != was_b) {
        was = n; was_b = blocking_now;
        bool es = plat_ui_lang() == 2;
        if (!blocking_now) wcscpy(tray.szTip, es ? L"Not Meow: libre" : L"Not Meow: free");
        else if (!n) wcscpy(tray.szTip, es ? L"Not Meow: vigilando" : L"Not Meow: watching");
        else swprintf(tray.szTip, 64, es ? L"Not Meow: tapando %d %ls" : L"Not Meow: covering %d %ls", n, es ? (n == 1 ? L"ventana" : L"ventanas") : (n == 1 ? L"window" : L"windows"));
        tray.uFlags = NIF_TIP; Shell_NotifyIconW(NIM_MODIFY, &tray);
    }
    in_scan = false;
}
static bool animate_cats(void) {
    bool any = false; uint32_t now = GetTickCount();
    for (int i = 0; i < COVERS; i++) {
        Cover *c = &cover[i];
        if (!c->used) continue;
        any = true;
        if (cat_step(&c->k, now)) {
            if (c->k.gone) { cover_free(c); continue; }
            cover_draw_cat(c);
        }
    }
    return any;
}
static void CALLBACK win_event(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child, DWORD thread, DWORD t) {
    (void)hk; (void)child; (void)thread; (void)t;
    if (obj != OBJID_WINDOW || !h || in_scan) return;
    Cover *c = cover_of(h);
    if (!c || !c->veil_up) {
        if (ev == EVENT_SYSTEM_FOREGROUND && blocking_now && !ours(h)) scan();   // a blocked app opened a new window
        return;
    }
    if (ev == EVENT_SYSTEM_FOREGROUND) take_focus(c);
    else if (ev == EVENT_SYSTEM_MINIMIZESTART) cover_end(c, true);
    else { cover_place(c, false); cover_draw_cat(c); }
}

// ---- tray ---------------------------------------------------------------------------------------
static void tray_add(void) {
    tray = (NOTIFYICONDATAW){ .cbSize = sizeof tray, .hWnd = msg_win, .uID = 1, .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP, .uCallbackMessage = WM_TRAY };
    tray.hIcon = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcscpy(tray.szTip, L"Not Meow");
    Shell_NotifyIconW(NIM_ADD, &tray);
}
// Its own struct: scan() keeps changing the flags of the other one.
void plat_notify(const char *title, const char *text) {
    NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = msg_win, .uID = 1, .uFlags = NIF_INFO | NIF_REALTIME,
                          .dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON | NIIF_RESPECT_QUIET_TIME };
    n.hBalloonIcon = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    wchar_t *t = wide(title), *x = wide(text);
    wcsncpy(n.szInfoTitle, t, sizeof n.szInfoTitle / sizeof *n.szInfoTitle - 1);     // the rest of n is zeros
    wcsncpy(n.szInfo, x, sizeof n.szInfo / sizeof *n.szInfo - 1);
    free(t); free(x);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}
static void tray_menu(void) {
    bool es = plat_ui_lang() == 2;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, MENU_OPEN, es ? L"Abrir Not Meow" : L"Open Not Meow");
    AppendMenuW(m, MF_SEPARATOR, 0, 0);
    AppendMenuW(m, MF_STRING, MENU_QUIT, es ? L"Salir" : L"Quit");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(msg_win);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, msg_win, 0);
    PostMessageW(msg_win, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (id == MENU_OPEN) plat_show_main();
    else if (id == MENU_QUIT && app_wants_quit()) running = false;
}
static UINT taskbar_created;
static LRESULT CALLBACK msg_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TRAY) {
        UINT e = LOWORD(lp);
        if (e == WM_LBUTTONUP || e == NIN_SELECT || e == WM_LBUTTONDBLCLK || e == NIN_BALLOONUSERCLICK) plat_show_main();
        else if (e == WM_RBUTTONUP || e == WM_CONTEXTMENU) tray_menu();
        return 0;
    }
    if (m == WM_SHOW_MAIN) { plat_show_main(); return 0; }
    if (m == WM_CHOOSE) { choose_now(); return 0; }
    if (m == taskbar_created && taskbar_created) { tray_add(); return 0; }
    if (m == WM_QUERYENDSESSION) { app_save_now(); return TRUE; }
    return DefWindowProcW(h, m, wp, lp);
}

// ---- the test shots for the automatic build ----------------------------------------------------
// NOTMEOW_SHOT=path makes the main window draw one frame and save it as a .bmp.
static void save_bmp(const wchar_t *path, const Canvas *c) {
    FILE *f = _wfopen(path, L"wb"); if (!f) return;
    BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof(BITMAPINFOHEADER) + c->w * c->h * 4), 0, 0, sizeof fh + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER ih = { sizeof ih, c->w, -c->h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(c->px, 4, (size_t)(c->w * c->h), f);
    fclose(f);
}

// ---- the browser extension's helper -------------------------------------------------------------
// The browser starts this same program with its origin as the argument and talks
// over stdin and stdout. We only pass navegador.json on; reading is just to
// notice when the browser goes away.
static HANDLE br_in, br_out;
static DWORD WINAPI br_reader(LPVOID p) {
    (void)p;
    unsigned char b[512]; DWORD n;
    while (ReadFile(br_in, b, sizeof b, &n, 0) && n) {}
    ExitProcess(0);
    return 0;
}
static int br_wait(void *c, int ms) { (void)c; Sleep((DWORD)ms); return 0; }
static int br_read(void *c, void *b, int n) { (void)c; (void)b; (void)n; return 0; }
static bool br_write(void *c, const void *b, int n) { (void)c; DWORD w = 0; return WriteFile(br_out, b, (DWORD)n, &w, 0) && (int)w == n; }
static int run_host(void) {
    br_in = GetStdHandle(STD_INPUT_HANDLE); br_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!br_in || br_in == INVALID_HANDLE_VALUE || !br_out || br_out == INVALID_HANDLE_VALUE) return 1;
    HANDLE th = CreateThread(0, 0, br_reader, 0, 0, 0);
    if (th) CloseHandle(th);
    BridgeIO io = { 0, br_wait, br_read, br_write, plat_now, plat_read_file, plat_write_file };
    return bridge_host(plat_data_dir(), &io, 0);
}

// Chrome, Edge, Brave and Firefox look for us in the registry, under the current user only.
static void reg_default(const wchar_t *key, const wchar_t *value) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, 0, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, 0, &k, 0) != ERROR_SUCCESS) return;
    wchar_t have[MAX_PATH * 2]; DWORD sz = sizeof have, type = 0;
    if (RegQueryValueExW(k, 0, 0, &type, (BYTE *)have, &sz) != ERROR_SUCCESS || type != REG_SZ || wcscmp(have, value))
        RegSetValueExW(k, 0, 0, REG_SZ, (const BYTE *)value, (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
}
void plat_bridge_register(void) {
    wchar_t exe[MAX_PATH]; char exe8[MAX_PATH * 3], js[4096], path[800], fpath[800];
    if (!GetModuleFileNameW(0, exe, MAX_PATH)) return;
    narrow(exe, exe8, sizeof exe8);
    snprintf(path, sizeof path, "%s/" BRIDGE_NAME ".json", plat_data_dir());
    snprintf(fpath, sizeof fpath, "%s/" BRIDGE_NAME ".firefox.json", plat_data_dir());
    int n = bridge_manifest(exe8, false, js, sizeof js);
    if (n <= 0 || n >= (int)sizeof js || !plat_write_file(path, js, (size_t)n)) return;
    n = bridge_manifest(exe8, true, js, sizeof js);
    bool ff = n > 0 && n < (int)sizeof js && plat_write_file(fpath, js, (size_t)n);
    wchar_t *w = wpath(path), *wf = wpath(fpath);
    static const wchar_t *keys[] = {
        L"Software\\Google\\Chrome\\NativeMessagingHosts\\" L"" BRIDGE_NAME,
        L"Software\\Microsoft\\Edge\\NativeMessagingHosts\\" L"" BRIDGE_NAME,
        L"Software\\Chromium\\NativeMessagingHosts\\" L"" BRIDGE_NAME,
        L"Software\\BraveSoftware\\Brave-Browser\\NativeMessagingHosts\\" L"" BRIDGE_NAME,
    };
    for (int i = 0; i < 4; i++) reg_default(keys[i], w);
    if (ff) reg_default(L"Software\\Mozilla\\NativeMessagingHosts\\" L"" BRIDGE_NAME, wf);
    free(w); free(wf);
}

// ---- start ----------------------------------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show_cmd) {
    (void)prev; (void)show_cmd;
    inst = hi;
    InitializeCriticalSection(&req_lock);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)cmd;
    bool hidden = false, updated = false, show_after = false;
    for (int i = 1; i < argc; i++) {                 // started by a browser for the extension
        char a8[1024]; narrow(argv[i], a8, sizeof a8);
        if (bridge_is_host_arg(a8)) return run_host();
    }
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--login")) hidden = true;
        if (!wcscmp(argv[i], L"--updated") && i + 1 < argc) { after_update((DWORD)wcstoul(argv[i + 1], 0, 10)); updated = true; hidden = true; }
        if (!wcscmp(argv[i], L"--show")) show_after = true;
        if (!wcscmp(argv[i], L"--groups-selftest") && i + 1 < argc) {   // for the automatic build: the groups against server/dev.mjs
            char base[512]; narrow(argv[i + 1], base, sizeof base);
            return app_groups_selftest(base);
        }
        if (!wcscmp(argv[i], L"--update-selftest") && i + 1 < argc) {   // for the automatic build: replace ourselves from a pretend GitHub
            char base[512]; narrow(argv[i + 1], base, sizeof base);
            return app_update_selftest(base);
        }
        if (!wcscmp(argv[i], L"--selftest") && i + 1 < argc) {       // for the automatic build: talk to a pretend Canvas
            char base[512]; narrow(argv[i + 1], base, sizeof base);
            return app_selftest(base);
        }
    }
    HANDLE one = CreateMutexW(0, TRUE, L"Local\\NotMeow.one");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"NotMeowMsg", 0);
        if (other) PostMessageW(other, WM_SHOW_MAIN, 0, 0);
        return 0;
    }
    CoInitializeEx(0, COINIT_APARTMENTTHREADED);

    WNDCLASSW wc = { .lpfnWndProc = msg_proc, .hInstance = inst, .lpszClassName = L"NotMeowMsg" };
    RegisterClassW(&wc);
    msg_win = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"Not Meow", WS_POPUP, 0, 0, 0, 0, 0, 0, inst, 0);
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    HICON big = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    WNDCLASSW mc = { .style = CS_DROPSHADOW, .lpfnWndProc = main_proc, .hInstance = inst, .lpszClassName = L"NotMeowMain", .hIcon = big, .hCursor = LoadCursor(0, IDC_ARROW) };
    RegisterClassW(&mc);
    WNDCLASSW vc = { .lpfnWndProc = veil_proc, .hInstance = inst, .lpszClassName = L"NotMeowVeil", .hIcon = big };
    RegisterClassW(&vc);
    WNDCLASSW kc = { .lpfnWndProc = cat_proc, .hInstance = inst, .lpszClassName = L"NotMeowCat" };
    RegisterClassW(&kc);
    // No system frame: the app draws its own band, minimize and close buttons, and you drag it by the band.
    main_win = CreateWindowExW(WS_EX_APPWINDOW, L"NotMeowMain", L"Not Meow", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                               0, 0, 100, 100, 0, 0, inst, 0);
    DWORD square = 1;                                          // DWMWCP_DONOTROUND: keep the pixel corners on Windows 11
    DwmSetWindowAttribute(main_win, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &square, sizeof square);
    art = canvas_new(APP_W, APP_H);
    cat_art = canvas_new(CAT_W, CAT_H);
    card_art = canvas_new(CARD_W, CARD_H);
    in.mx = in.my = -1;
    tray_add();
    app_init();
    size_main(true);

    wchar_t shot[MAX_PATH];
    if (GetEnvironmentVariableW(L"NOTMEOW_SHOT", shot, MAX_PATH)) {
        app_frame(&art, &in); app_frame(&art, &in);
        save_bmp(shot, &art);
    }
    if (updated) app_updated();
    if (!hidden || show_after) { ShowWindow(main_win, SW_SHOW); SetForegroundWindow(main_win); }

    hook_fg = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZESTART, 0, win_event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    hook_move = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, 0, win_event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    HANDLE timer = CreateWaitableTimerW(0, FALSE, 0);
    DWORD next_tick = 0, next_scan = 0, next_frame = 0;
    while (running) {
        MSG m;
        while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) running = false;
            TranslateMessage(&m); DispatchMessageW(&m);
        }
        DWORD t = GetTickCount();
        if ((int)(t - next_tick) >= 0) { next_tick = t + 100; app_tick(); }
        if ((int)(t - next_scan) >= 0) { next_scan = t + 250; scan(); }
        bool cats = animate_cats();
        bool shown = IsWindowVisible(main_win) && !IsIconic(main_win);
        if (shown && ((int)(t - next_frame) >= 0 || main_dirty)) {
            next_frame = t + (GetForegroundWindow() == main_win ? 33 : 250);
            frame_main();
        }
        int wait = shown || cats ? 33 : 100;
        LARGE_INTEGER due = { .QuadPart = -(LONGLONG)wait * 10000 };
        SetWaitableTimer(timer, &due, 0, 0, 0, FALSE);
        MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    for (int i = 0; i < COVERS; i++) if (cover[i].used) cover_free(&cover[i]);
    UnhookWinEvent(hook_fg); UnhookWinEvent(hook_move);
    app_save_now();
    Shell_NotifyIconW(NIM_DELETE, &tray);
    ReleaseMutex(one);
    return 0;
}
