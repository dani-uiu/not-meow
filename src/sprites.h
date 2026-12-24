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
// mk: per frame, where the head's parts are (tools/marcas.py): the nose's x times two, the
// head's top, the eyes, the neck, and the left and right ear tips (x, y; -1 when hidden).
// -128 first: no head to dress. al: per frame, how opaque the picture is (fading in and out).
// dog: Luna's pictures. seated: the neck shows (sitting pictures).
typedef struct { short w, h, ay, n; const unsigned short *ms; const unsigned *off; const signed char *mk; const unsigned char *al; unsigned char dog, seated; } SprSet;

// The shop's accessories and beds (tools/accesorios.py). An accessory sits on a part of the
// head: on top (sinking `sink` rows), at an ear tip plus (dx, dy), over the eyes (`row` rows
// above them) or at the neck plus dy (lie_dy when lying). lie: its version for lying
// pictures, lie_no: none there. luna: Luna wears it too (neck things: she has her bandana).
// A bed goes behind the lying cat, its back at (bx, ay + by) of the cat's picture, and
// some have a front drawn over the cat at (fx, ay + fy).
enum { ACC_MONO, ACC_FLOR, ACC_GORRITO, ACC_COPA, ACC_FIESTA, ACC_BOINA, ACC_LENTES, ACC_SOL, ACC_COLLAR, ACC_BUFANDA,
       ACC_CORBATIN, ACC_MEDALLA, ACC_BIRRETE, ACC_MAGO, ACC_CORONA, ACC_N };
enum { BED_CAJA, BED_COJIN, BED_CANASTA, BED_COBIJA, BED_N };
enum { AK_HEAD, AK_EAR_L, AK_EAR_R, AK_EYES, AK_NECK };
typedef struct { const SprSet *pic, *lie; char kind; short sink, dx, dy, row, lie_dy; bool luna, lie_no; } SprAcc;
typedef struct { const SprSet *back; short bx, by; const SprSet *front; short fx, fy; } SprBed;
const SprAcc *spr_acc(int id);             // null for none
const SprBed *spr_bed(int id);

const SprSet *spr_anim(int who, int anim);
const SprSet *spr_sit(int who, int emo);
const SprSet *spr_icon(int icon);
void spr_draw(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip);
// A cat picture with what it wears: the accessory (ACC_*, -1 none) over it.
void spr_draw_dressed(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip, int acc);
// Where that accessory goes on that picture (from its top left, unflipped), and which picture.
bool spr_acc_place(const SprSet *s, int frame, int acc, const SprSet **pic, int *x, int *y);
