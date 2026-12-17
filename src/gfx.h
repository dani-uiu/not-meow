// A small software canvas. Everything is drawn in "art pixels" and scaled up
// by a whole number on the way to the screen. Colours are 0xAARRGGBB with
// straight alpha. The font comes from Tomcoonery.
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef uint32_t u32;
typedef uint8_t u8;

typedef struct { int w, h; u32 *px; } Canvas;

#define INK    0xFF54423Au   // the cats' outline brown, used for text and lines
#define CREAM  0xFFFBF6EAu
#define PAPER  0xFFF3EBDCu
#define SHADOW 0xFFDDD3C3u
#define ACCENT 0xFFD9604Fu
#define GOOD   0xFF57835Cu
#define MUTED  0xFF8C7F78u
#define HEAD   0xFFE9DBC4u   // the bands at the top and bottom of the window
#define FIELD  0xFFFFFCF6u   // inside a text field
#define DOT    0xFFE9E0CFu   // the faint dots on the paper

// Lighter or darker versions of a colour, for button edges.
#define DARKER(v) mix((v), INK, 0.35f)
#define LIGHTER(v) mix((v), 0xFFFFFFFFu, 0.35f)

Canvas canvas_new(int w, int h);
void canvas_free(Canvas *c);
void clear(Canvas *c, u32 v);

static inline void put(Canvas *c, int x, int y, u32 v) {
    if ((unsigned)x < (unsigned)c->w && (unsigned)y < (unsigned)c->h) c->px[y * c->w + x] = v;
}
void blend(Canvas *c, int x, int y, u32 v);            // "over", straight alpha
void rect(Canvas *c, int x, int y, int w, int h, u32 v); // blended
void frame(Canvas *c, int x, int y, int w, int h, u32 v);// 1px border
void hline(Canvas *c, int x, int y, int w, u32 v);
u32 mix(u32 a, u32 b, float t);
// A box with its corners cut by one pixel, the rounded look of pixel art.
// A border with zero alpha draws no border.
void box(Canvas *c, int x, int y, int w, int h, u32 fill, u32 border);
// The window's background: paper with a faint grid of dots.
void paper(Canvas *c, int y, int h);

int text_w(const char *utf8);
void text(Canvas *c, const char *utf8, int x, int y, u32 v);
#define FONT_H 9
// Draws as many whole words as fit in width w, starting at y; returns lines used.
int text_wrap(Canvas *c, const char *utf8, int x, int y, int w, u32 v, int max_lines);
// Cuts with an ellipsis so it fits in w. Writes into buf.
const char *text_fit(const char *utf8, int w, char *buf, int cap);
