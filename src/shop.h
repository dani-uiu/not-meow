// Croquetas and the shop. You earn croquetas by finishing tasks and work turns,
// up to a limit a day, and spend them on accessories and beds for your cat. A few
// accessories are not for sale: they come with a streak.
#pragma once
#include "nm.h"
#include "sprites.h"

#define COINS_DAY_MAX 100          // what one day can give at most
#define COINS_TURN 5               // a work turn of a block that ended with the cat still on

// The shop's items: the accessories (ACC_*) first, then the beds (BED_*).
enum { IT_BED0 = ACC_N, IT_N = ACC_N + BED_N };
typedef struct { const char *es, *en; int price, streak; } Item;   // streak > 0: not for sale
const Item *shop_item(int it);
bool item_is_bed(int it);

// How many croquetas finishing this task gives (before the day's limit).
int coins_for(const Task *t);
// Adds croquetas, keeping the day's limit. Returns how many were really added.
int coins_add(Settings *s, int n, i64 now);
// Call often: a work turn that ends while the cat was on gives COINS_TURN.
// Returns the croquetas it just gave (0 most of the time).
int coins_turns(Model *m, i64 now);

// The week's focus minutes, for the groups. A new week starts from 0.
void iso_week(i64 now, char out[10]);                // local time, like 2027-W02
void focus_add(Settings *s, int minutes, i64 now);
int focus_this_week(const Settings *s, i64 now);

bool item_owned(const Settings *s, int it);          // bought, or its streak was reached
enum { BUY_OK, BUY_SHORT, BUY_STREAK, BUY_HAVE };
int shop_buy(Settings *s, int it);
// Wear it (or take it off when it is already on). Only what you own.
bool shop_wear(Settings *s, int it);
int worn_acc(const Settings *s);                     // ACC_* or -1
int worn_bed(const Settings *s);                     // BED_* or -1
