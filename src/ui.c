#include "ui.h"
#include <string.h>

Ui ui;

static int len_utf8_back(const char *s, int n) { int i = n - 1; while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--; return i < 0 ? 0 : i; }

void ui_begin(Canvas *c, const Input *in) {
    ui.c = c; ui.in = in; ui.hand = false;
    if (in->pressed) ui.focus_next = 0;          // clicking elsewhere drops the focus
    else ui.focus_next = ui.focus;
}
void ui_end(void) { ui.focus = ui.focus_next; }

bool hit(int x, int y, int w, int h) {
    y -= ui.scroll;
    return ui.in->mx >= x && ui.in->mx < x + w && ui.in->my >= y && ui.in->my < y + h;
}
void panel(int x, int y, int w, int h) {
    y -= ui.scroll;
    rect(ui.c, x + 1, y + 1, w - 2, h - 2, CREAM);
    frame(ui.c, x, y, w, h, INK);
    hline(ui.c, x + 1, y + h, w - 1, SHADOW);
}
void label(int x, int y, const char *s, u32 col) { text(ui.c, s, x, y - ui.scroll, col); }
int wrap(int x, int y, int w, const char *s, u32 col, int max_lines) {
    return text_wrap(ui.c, s, x, y - ui.scroll, w, col, max_lines) * (FONT_H + 3);
}

bool button(int x, int y, int w, int h, const char *lab, int style) {
    bool over = hit(x, y, w, h), down = over && ui.in->down;
    if (over) ui.hand = true;
    int yy = y - ui.scroll + (down ? 1 : 0);
    u32 face = style == B_MAIN ? ACCENT : style == B_DANGER ? 0xFFB7493Cu : style == B_QUIET ? PAPER : CREAM;
    u32 ink = style == B_MAIN || style == B_DANGER ? CREAM : INK;
    if (over && !down) face = mix(face, 0xFFFFFFFFu, style == B_MAIN || style == B_DANGER ? 0.12f : 0.4f);
    if (style != B_QUIET || over) {
        rect(ui.c, x + 1, yy + 1, w - 2, h - 2, face);
        frame(ui.c, x, yy, w, h, INK);
        if (!down) hline(ui.c, x + 1, yy + h, w - 1, SHADOW);
    }
    char buf[256];
    const char *s = text_fit(lab, w - 8, buf, sizeof buf);
    text(ui.c, s, x + (w - text_w(s)) / 2, yy + (h - 7) / 2, ink);
    return over && ui.in->pressed;
}
bool link_text(int x, int y, const char *lab) {
    int w = text_w(lab);
    bool over = hit(x, y - 2, w, 12);
    if (over) ui.hand = true;
    text(ui.c, lab, x, y - ui.scroll, over ? ACCENT : INK);
    hline(ui.c, x, y - ui.scroll + 9, w, over ? ACCENT : MUTED);
    return over && ui.in->pressed;
}

bool field(int id, int x, int y, int w, char *buf, int cap, const char *hint, bool secret) {
    const int h = 16;
    bool over = hit(x, y, w, h);
    if (over) ui.hand = true;
    if (over && ui.in->pressed) ui.focus_next = id;
    bool focused = ui.focus == id && ui.focus_next == id;
    bool enter = false;
    if (focused) {
        const Input *in = ui.in;
        if (in->text[0]) {
            size_t n = strlen(buf);
            for (const char *t = in->text; *t && n + 1 < (size_t)cap; t++) {
                if ((unsigned char)*t < 32) continue;     // line breaks from a paste
                buf[n++] = *t;
            }
            buf[n] = 0;
            str_copy(buf, buf, (size_t)cap);              // no half characters at the end
        }
        if (in->key == KEY_BACK) { int n = (int)strlen(buf); if (n) buf[len_utf8_back(buf, n)] = 0; }
        if (in->key == KEY_ENTER) enter = true;
        if (in->key == KEY_ESC) ui.focus_next = 0;
    }
    int yy = y - ui.scroll;
    rect(ui.c, x + 1, yy + 1, w - 2, h - 2, focused ? 0xFFFFFFFFu : CREAM);
    frame(ui.c, x, yy, w, h, focused ? ACCENT : INK);
    char shown[600];
    if (secret && buf[0]) {
        int n = 0; for (const char *p = buf; *p && n < 60; p++) if (((unsigned char)*p & 0xC0) != 0x80) shown[n++] = '*';
        shown[n] = 0;
    } else str_copy(shown, buf, sizeof shown);
    // show the end of long text, where you are typing
    const char *s = shown;
    while (text_w(s) > w - 10 && *s) s += 1;
    while (((unsigned char)*s & 0xC0) == 0x80) s++;
    if (!buf[0] && !focused) text(ui.c, hint, x + 4, yy + 5, MUTED);
    else text(ui.c, s, x + 4, yy + 5, INK);
    if (focused && (plat_ticks() / 500) % 2 == 0) rect(ui.c, x + 5 + text_w(s), yy + 3, 1, 10, INK);
    return enter;
}

bool toggle(int x, int y, const char *lab, bool *v) {
    int w = 12 + text_w(lab) + 6;
    bool over = hit(x, y, w, 12);
    if (over) ui.hand = true;
    int yy = y - ui.scroll;
    rect(ui.c, x + 1, yy + 1, 8, 8, CREAM);
    frame(ui.c, x, yy, 10, 10, INK);
    if (*v) rect(ui.c, x + 2, yy + 2, 6, 6, ACCENT);
    text(ui.c, lab, x + 15, yy + 1, INK);
    if (over && ui.in->pressed) { *v = !*v; return true; }
    return false;
}
bool stepper(int x, int y, int w, const char *value, int *n, int lo, int hi, int step) {
    bool changed = false;
    if (button(x, y, 16, 16, "-", B_PLAIN) && *n - step >= lo) { *n -= step; changed = true; }
    if (button(x + w - 16, y, 16, 16, "+", B_PLAIN) && *n + step <= hi) { *n += step; changed = true; }
    char buf[128];
    const char *s = text_fit(value, w - 40, buf, sizeof buf);
    text(ui.c, s, x + (w - text_w(s)) / 2, y - ui.scroll + 5, INK);
    return changed;
}
bool chips(int x, int y, const char **labels, int n, int *sel) {
    bool changed = false;
    for (int i = 0; i < n; i++) {
        int w = text_w(labels[i]) + 12;
        bool on = *sel == i, over = hit(x, y, w, 15);
        if (over) ui.hand = true;
        int yy = y - ui.scroll;
        rect(ui.c, x + 1, yy + 1, w - 2, 13, on ? INK : over ? 0xFFFFFFFFu : CREAM);
        frame(ui.c, x, yy, w, 15, INK);
        text(ui.c, labels[i], x + 6, yy + 4, on ? CREAM : INK);
        if (over && ui.in->pressed && !on) { *sel = i; changed = true; }
        x += w + 4;
    }
    return changed;
}
