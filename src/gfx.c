#include "gfx.h"
#include <stdlib.h>
#include <string.h>

Canvas canvas_new(int w, int h) { return (Canvas){ w, h, calloc((size_t)w * h, 4) }; }
void canvas_free(Canvas *c) { free(c->px); c->px = 0; }
void clear(Canvas *c, u32 v) { for (int i = 0; i < c->w * c->h; i++) c->px[i] = v; }

void blend(Canvas *c, int x, int y, u32 v) {
    if ((unsigned)x >= (unsigned)c->w || (unsigned)y >= (unsigned)c->h) return;
    u32 a = v >> 24;
    if (a == 255) { c->px[y * c->w + x] = v; return; }
    if (a == 0) return;
    u32 d = c->px[y * c->w + x], da = d >> 24;
    u32 oa = a + da * (255 - a) / 255;
    if (!oa) return;
    u32 o = oa << 24;
    for (int s = 0; s <= 16; s += 8) {
        u32 sc = (v >> s) & 255, dc = (d >> s) & 255;
        o |= ((sc * a + dc * da * (255 - a) / 255) / oa) << s;
    }
    c->px[y * c->w + x] = o;
}
void rect(Canvas *c, int x, int y, int w, int h, u32 v) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) blend(c, i, j, v);
}
void hline(Canvas *c, int x, int y, int w, u32 v) { rect(c, x, y, w, 1, v); }
void frame(Canvas *c, int x, int y, int w, int h, u32 v) {
    rect(c, x, y, w, 1, v); rect(c, x, y + h - 1, w, 1, v);
    rect(c, x, y + 1, 1, h - 2, v); rect(c, x + w - 1, y + 1, 1, h - 2, v);
}
void box(Canvas *c, int x, int y, int w, int h, u32 fill, u32 border) {
    if (w < 3 || h < 3) { rect(c, x, y, w, h, fill); return; }
    if (border >> 24) {
        rect(c, x + 1, y, w - 2, 1, border); rect(c, x + 1, y + h - 1, w - 2, 1, border);
        rect(c, x, y + 1, 1, h - 2, border); rect(c, x + w - 1, y + 1, 1, h - 2, border);
        rect(c, x + 1, y + 1, w - 2, h - 2, fill);
    } else {
        rect(c, x + 1, y, w - 2, h, fill);
        rect(c, x, y + 1, 1, h - 2, fill); rect(c, x + w - 1, y + 1, 1, h - 2, fill);
    }
}
void paper(Canvas *c, int y, int h) {
    rect(c, 0, y, c->w, h, PAPER);
    for (int j = y; j < y + h; j++) if (j % 6 == 0)
        for (int i = (j / 6 % 2) * 3; i < c->w; i += 6) put(c, i, j, DOT);
}
u32 mix(u32 a, u32 b, float t) {
    u32 o = 0;
    for (int s = 0; s <= 24; s += 8) {
        int ca = (a >> s) & 255, cb = (b >> s) & 255;
        o |= (u32)(ca + (cb - ca) * t + .5f) << s;
    }
    return o;
}

static int cp_len(const char *s) {
    unsigned char c = (unsigned char)*s;
    return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}
const char *text_fit(const char *s, int w, char *buf, int cap) {
    if (text_w(s) <= w) return s;
    int ell = text_w("\xE2\x80\xA6"), n = 0;
    char tmp[512];
    while (s[n] && n < cap - 4 && n < (int)sizeof tmp - 1) {
        int l = cp_len(s + n);
        memcpy(tmp, s, (size_t)(n + l)); tmp[n + l] = 0;
        if (text_w(tmp) + ell > w) break;
        n += l;
    }
    memcpy(buf, s, (size_t)n); memcpy(buf + n, "\xE2\x80\xA6", 4);
    return buf;
}
int text_wrap(Canvas *c, const char *s, int x, int y, int w, u32 v, int max_lines) {
    char line[512]; int lines = 0;
    while (*s && lines < max_lines) {
        while (*s == ' ') s++;
        int best = 0, i = 0;
        while (1) {                                 // longest run of whole words that fits
            int j = i;
            while (s[j] && s[j] != ' ' && s[j] != '\n') j++;
            if (j >= (int)sizeof line) break;
            memcpy(line, s, (size_t)j); line[j] = 0;
            if (text_w(line) > w && best) break;
            best = j;
            if (!s[j] || s[j] == '\n') break;
            i = j + 1;
        }
        if (!best) break;
        memcpy(line, s, (size_t)best); line[best] = 0;
        if (lines == max_lines - 1 && s[best] && s[best] != '\n') { char b2[520]; text(c, text_fit(s, w, b2, sizeof b2), x, y, v); }
        else text(c, line, x, y, v);
        s += best; if (*s == '\n') s++;
        lines++; y += FONT_H + 3;
    }
    return lines;
}

// One step darker or lighter inside the palette, so button edges stay on it.
u32 darker(u32 v) {
    if (v == ACCENT) return DANGER;
    if (v == WHITE || v == CREAM) return SHADOW;
    if (v == PAPER || v == SHADOW) return MUTED;
    return INK;
}
u32 lighter(u32 v) {
    if (v == ACCENT) return BLUSH;
    if (v == DANGER) return ACCENT;
    return WHITE;
}
