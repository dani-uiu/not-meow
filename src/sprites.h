// The approved pictures: three cats and Luna, sitting and lying on a window,
// plus the small icons. The data lives in sprites.c, made by tools/sprites.py.
#pragma once
#include "gfx.h"

enum { WHO_MISIFUS, WHO_TRIKI, WHO_DAMI, WHO_LUNA, WHO_HIGGS, WHO_MOLLY, WHO_FELIX, WHO_PULGA, WHO_PANPAN, WHO_BISCUIT, WHO_N };
// For Luna, AN_SORPRESA is her tail wag.
enum { AN_REPOSO, AN_SORPRESA, AN_LLEGAR, AN_ECHADO, AN_MOLESTO, AN_DORMIDO, AN_IRSE, AN_N };
enum { EMO_NEUTRAL, EMO_MOLESTO, EMO_CONTENTO, EMO_SUENO, EMO_SORPRESA };
enum { IC_TIMER, IC_LISTO, IC_HUELLA, IC_ARCHIVO, IC_ESCUELA, IC_COMMIT, IC_TESTIGO, IC_CANDADO, IC_CORAZON,
       IC_APP_MISIFUS, IC_APP_TRIKI, IC_APP_DAMI };

// ay: the row where the window's top edge goes (lying poses), or the height.
typedef struct { short w, h, ay, n; const unsigned short *ms; const unsigned *off; } SprSet;

const SprSet *spr_anim(int who, int anim);
const SprSet *spr_sit(int who, int emo);
const SprSet *spr_icon(int icon);
void spr_draw(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip);
