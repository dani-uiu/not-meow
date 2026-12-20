// Groups of friends: the app's side of server/worker.js. Here only the words that
// go and come back; app.c asks and draws.
#pragma once
#include "nm.h"

#define GROUPS_API "https://notmeow.daniui.dev/api" // NOTMEOW_GROUPS changes it (tests, your own server)
#define FRIENDS_MAX 20

typedef struct { char name[32]; int who, acc, streak, minutes, goal, bet; bool me; } Friend;
typedef struct { char code[8], name[32], week[10]; Friend f[FRIENDS_MAX]; int n; } GroupView;
typedef struct { int payout, bet; bool won, had_bet, already; } Claim;

int who_from_key(const char *key);                   // "triki" -> WHO_TRIKI (Misifus if unknown)
const char *who_key(int who);
// {"name":...,"cat":...,"acc":...,"streak":...} for creating or updating your account.
int groups_profile(const Settings *s, int acc, char *out, int cap);
bool groups_read_token(const char *body, char *token, int cap);
bool groups_read_group(const char *body, char *code, char *name, int name_cap);
bool groups_read_view(const char *body, GroupView *g);
bool groups_read_claim(const char *body, Claim *c);
// The server's "error" word ("full", "group", "already"...), or "".
const char *groups_error(const char *body, char *out, int cap);
