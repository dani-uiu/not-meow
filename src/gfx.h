// A small software canvas. Everything is drawn in "art pixels" and scaled up
// by a whole number on the way to the screen. Colours are 0xAARRGGBB with
// straight alpha. The font comes from Tomcoonery.
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef uint32_t u32;
typedef uint8_t u8;

typedef struct { int w, h; u32 *px; } Canvas;

// Interface colours, all from the Not Meow palette (tools/paleta.py).
#define INK    0xFF543A42u   // contorno: the cats' outline, used for text and lines
#define CREAM  0xFFFBF6EAu   // nata
#define PAPER  0xFFF3ECDFu   // papel
#define SHADOW 0xFFE0D5C5u   // hueso
#define ACCENT 0xFFDC6250u   // acento
#define DANGER 0xFFA8433Au   // peligro
#define GOOD   0xFF5C8A5Cu   // hoja
#define MUTED  0xFF7A6870u   // ciruela
#define WHITE  0xFFFFFDF8u   // blanco
#define NIGHT  0xFF1F1A24u   // noche
#define HEAD   SHADOW        // hueso: the bands at the top and bottom of the window
#define FIELD  CREAM         // nata: inside a text field
#define DOT    SHADOW        // hueso: the faint dots on the paper
#define VANILLA 0xFFFCE4C2u  // vainilla: the icon tile of a task that counts
#define BLUSH  0xFFF2A4A4u   // oreja: the light edge of a red button

// The palette colour one step darker or lighter, for button edges.
u32 darker(u32 v);
u32 lighter(u32 v);
#define DARKER(v) darker(v)
#define LIGHTER(v) lighter(v)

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
