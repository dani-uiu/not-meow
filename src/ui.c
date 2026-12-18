#include "ui.h"
#include <string.h>
#include <stdio.h>

Ui ui;

static int len_utf8_back(const char *s, int n) { int i = n - 1; while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--; return i < 0 ? 0 : i; }

void ui_begin(Canvas *c, const Input *in) {
    ui.c = c; ui.in = in; ui.hand = false; ui.edited = false;
    if (in->pressed) ui.focus_next = 0;          // clicking elsewhere drops the focus
    else ui.focus_next = ui.focus;
}
void ui_end(void) { ui.focus = ui.focus_next; }

bool over_area(int x, int y, int w, int h) {
    return ui.in->mx >= x && ui.in->mx < x + w && ui.in->my >= y && ui.in->my < y + h;
}
bool hit(int x, int y, int w, int h) {
    y -= ui.scroll;
    return ui.in->mx >= x && ui.in->mx < x + w && ui.in->my >= y && ui.in->my < y + h;
}
void panel(int x, int y, int w, int h) {
    y -= ui.scroll;
    box(ui.c, x, y, w, h, CREAM, INK);
    hline(ui.c, x + 2, y + h, w - 4, SHADOW);
}
void label(int x, int y, const char *s, u32 col) { text(ui.c, s, x, y - ui.scroll, col); }
int wrap(int x, int y, int w, const char *s, u32 col, int max_lines) {
    return text_wrap(ui.c, s, x, y - ui.scroll, w, col, max_lines) * (FONT_H + 3);
}

// A pixel button: cut corners, a light line on top and a darker lip at the
// bottom that disappears while you hold it down.
bool button(int x, int y, int w, int h, const char *lab, int style) {
    bool over = hit(x, y, w, h), down = over && ui.in->down;
    if (over) ui.hand = true;
    int yy = y - ui.scroll;
    u32 face = style == B_MAIN ? ACCENT : style == B_DANGER ? DANGER : CREAM;
    bool strong = style == B_MAIN || style == B_DANGER;
    u32 ink = strong ? CREAM : INK;
    u32 base = face;
    if (over && !down) { if (!strong) face = WHITE; }
    if (style != B_QUIET) {
        box(ui.c, x, yy, w, h, face, INK);
        if (!down) {
            rect(ui.c, x + 1, yy + h - 3, w - 2, 2, strong ? DARKER(base) : SHADOW);
            hline(ui.c, x + 2, yy + 1, w - 4, over && strong ? WHITE : LIGHTER(base));
        }
    } else if (over) box(ui.c, x, yy, w, h, WHITE, 0);
    char buf[256];
    const char *s = text_fit(lab, w - 8, buf, sizeof buf);
    int ty = yy + (h - (style == B_QUIET ? 7 : 9)) / 2 + (down ? 1 : 0);
    text(ui.c, s, x + (w - text_w(s)) / 2, ty, ink);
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
    // a little x at the right end empties the field in one click
    bool clear_over = buf[0] && hit(x + w - 14, y, 14, h);
    if (clear_over) { ui.hand = true; if (ui.in->pressed) { buf[0] = 0; ui.edited = true; } }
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
            ui.edited = true;
        }
        if (in->key == KEY_BACK) { int n = (int)strlen(buf); if (n) { buf[len_utf8_back(buf, n)] = 0; ui.edited = true; } }
        if (in->key == KEY_ENTER) enter = true;
        if (in->key == KEY_ESC) ui.focus_next = 0;
    }
    int yy = y - ui.scroll;
    box(ui.c, x, yy, w, h, focused ? WHITE : FIELD, focused ? ACCENT : INK);
    hline(ui.c, x + 1, yy + 1, w - 2, focused ? BLUSH : SHADOW);   // a little inset
    char shown[600], count[16] = "";
    int room = buf[0] ? w - 22 : w - 10;
    if (secret && buf[0]) {
        // stars, and when they do not fit, how many letters there are, so every Backspace shows
        int n = 0; for (const char *p = buf; *p && n < (int)sizeof shown - 1; p++) if (((unsigned char)*p & 0xC0) != 0x80) shown[n++] = '*';
        shown[n] = 0;
        if (text_w(shown) > room) { snprintf(count, sizeof count, "%d", n); room -= text_w(count) + 6; }
    } else str_copy(shown, buf, sizeof shown);
    // show the end of long text, where you are typing
    const char *s = shown;
    while (text_w(s) > room && *s) s += 1;
    while (((unsigned char)*s & 0xC0) == 0x80) s++;
    if (!buf[0] && !focused) text(ui.c, hint, x + 4, yy + 5, MUTED);
    else text(ui.c, s, x + 4, yy + 5, INK);
    if (focused && (plat_ticks() / 500) % 2 == 0) rect(ui.c, x + 5 + text_w(s), yy + 3, 1, 10, INK);
    if (count[0]) text(ui.c, count, x + w - 16 - text_w(count), yy + 5, MUTED);
    if (buf[0]) {
        u32 col = clear_over ? ACCENT : MUTED;
        int cx = x + w - 11, cy = yy + 5;
        for (int i = 0; i < 6; i++) { rect(ui.c, cx + i, cy + i, 1, 1, col); rect(ui.c, cx + 5 - i, cy + i, 1, 1, col); }
    }
    return enter;
}

bool toggle(int x, int y, const char *lab, bool *v) {
    int w = 12 + text_w(lab) + 6;
    bool over = hit(x, y, w, 12);
    if (over) ui.hand = true;
    int yy = y - ui.scroll;
    box(ui.c, x, yy, 10, 10, *v ? ACCENT : FIELD, over ? ACCENT : INK);
    if (*v) {                                     // a pixel check mark
        static const signed char ck[][2] = { {2,5},{3,6},{4,7},{5,6},{6,5},{7,4},{8,3},{2,4},{3,5},{4,6},{5,5},{6,4},{7,3} };
        for (size_t i = 0; i < sizeof ck / sizeof *ck; i++) put(ui.c, x + ck[i][0], yy + ck[i][1], CREAM);
    }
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
        box(ui.c, x, yy, w, 15, on ? INK : over ? WHITE : CREAM, INK);
        if (!on) rect(ui.c, x + 1, yy + 12, w - 2, 2, SHADOW);
        text(ui.c, labels[i], x + 6, yy + 3, on ? CREAM : INK);
        if (over && ui.in->pressed && !on) { *sel = i; changed = true; }
        x += w + 4;
    }
    return changed;
}
