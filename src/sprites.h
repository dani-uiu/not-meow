// The approved pictures: three cats and Luna, sitting and lying on a window,
// plus the small icons. The data lives in sprites.c, made by tools/sprites.py.
#pragma once
#include "gfx.h"

enum { WHO_MISIFUS, WHO_TRIKI, WHO_DAMI, WHO_LUNA, WHO_HIGGS, WHO_MOLLY, WHO_FELIX, WHO_PULGA, WHO_PANPAN, WHO_N };
// For Luna, AN_SORPRESA is her tail wag.
enum { AN_REPOSO, AN_SORPRESA, AN_LLEGAR, AN_ECHADO, AN_MOLESTO, AN_DORMIDO, AN_IRSE, AN_N };
enum { EMO_NEUTRAL, EMO_MOLESTO, EMO_CONTENTO, EMO_SUENO, EMO_SORPRESA };
enum { IC_TIMER, IC_LISTO, IC_HUELLA, IC_ARCHIVO, IC_ESCUELA, IC_COMMIT, IC_TESTIGO, IC_CANDADO, IC_CORAZON,
       IC_APP_MISIFUS, IC_APP_TRIKI, IC_APP_DAMI };

// ay: the row where the window's top edge goes (lying poses), or the height.
// ear: per frame, where the left ear's tip is (x, y), or -1 when the picture has none.
typedef struct { short w, h, ay, n; const unsigned short *ms; const unsigned *off; const signed char *ear; } SprSet;

// The shop's accessories and beds. An accessory goes at the left ear's tip plus (dx, dy);
// lying: it also shows on the lying cat (a collar does not, the chin hides the neck).
// A bed goes behind the lying cat, its back at (bx, ay + by) of the cat's picture, and
// some have a front drawn over the cat at (fx, ay + fy).
enum { ACC_MONO, ACC_FLOR, ACC_GORRITO, ACC_LENTES, ACC_COLLAR, ACC_BUFANDA, ACC_MEDALLA, ACC_BIRRETE, ACC_CORONA, ACC_N };
enum { BED_CAJA, BED_COJIN, BED_CANASTA, BED_N };
typedef struct { const SprSet *pic; short dx, dy; bool lying; } SprAcc;
typedef struct { const SprSet *back; short bx, by; const SprSet *front; short fx, fy; } SprBed;
const SprAcc *spr_acc(int id);             // null for none
const SprBed *spr_bed(int id);

const SprSet *spr_anim(int who, int anim);
const SprSet *spr_sit(int who, int emo);
const SprSet *spr_icon(int icon);
void spr_draw(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip);
// A cat picture with what it wears: the accessory (ACC_*, -1 none) over it. seated: a
// sitting picture, where the neck shows. Luna wears nothing.
void spr_draw_dressed(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip, int acc, bool seated);
