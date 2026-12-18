// Buttons, fields and lists drawn on the canvas, the immediate way: each
// frame you ask for a widget and it tells you if it was used.
#pragma once
#include "gfx.h"
#include "plat.h"

typedef struct { Canvas *c; const Input *in; int scroll; int focus, focus_next; bool hand; bool edited; } Ui;
extern Ui ui;

bool hit(int x, int y, int w, int h);
enum { B_PLAIN, B_MAIN, B_DANGER, B_QUIET };
bool button(int x, int y, int w, int h, const char *label, int style);
bool link_text(int x, int y, const char *label);
// A one-line text field. id must be unique on the screen. Returns true when Enter is pressed in it.
bool field(int id, int x, int y, int w, char *buf, int cap, const char *hint, bool secret);
// Is the pointer in this part of the window? Screen coordinates, not moved by the scroll.
bool over_area(int x, int y, int w, int h);
bool toggle(int x, int y, const char *label, bool *v);
// "−  value  +" ; returns true when it changed.
bool stepper(int x, int y, int w, const char *value, int *n, int lo, int hi, int step);
bool chips(int x, int y, const char **labels, int n, int *sel);
void panel(int x, int y, int w, int h);
void label(int x, int y, const char *s, u32 col);
int wrap(int x, int y, int w, const char *s, u32 col, int max_lines);  // returns height used
void ui_begin(Canvas *c, const Input *in);
void ui_end(void);
