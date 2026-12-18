// The bridge to the browser extension. The app writes what the cat is doing to
// navegador.json in its folder; the browser starts this same program as a
// "native messaging host" and it passes that file on, one message at a time.
#pragma once
#include "nm.h"

#define BRIDGE_NAME "dev.daniui.notmeow"
#define BRIDGE_CHROME_ID "ghabgagknoabkbamhibhdfkknmafjifn"
#define BRIDGE_FIREFOX_ID "not-meow@daniui.dev"
#define BRIDGE_STATE_FILE "navegador.json"
#define BRIDGE_SEEN_FILE "extension.txt"
#define BRIDGE_STALE 30            // seconds without news from the app: the app is closed

// Should forbidden websites be covered? Like should_block, but it does not need
// any forbidden app: someone may only want websites covered.
bool should_block_sites(const Model *m, i64 now);

// The state for the extension, as JSON. lang: 1 English, 2 Spanish.
int bridge_state(const Model *m, i64 now, int lang, char *out, int cap);

// The file that tells the browser where we are. exe: our own program.
// firefox: the Firefox format (allowed_extensions) instead of Chrome's.
int bridge_manifest(const char *exe, bool firefox, char *out, int cap);

// Is the browser starting us as its host? (looks at one argument)
bool bridge_is_host_arg(const char *arg);

// What the host needs from each operating system.
typedef struct {
    void *ctx;
    // Waits up to ms for something from the browser. 1: there is, 0: nothing, -1: the browser left.
    int (*wait)(void *ctx, int ms);
    int (*read)(void *ctx, void *buf, int n);          // what arrived; <= 0 when it left
    bool (*write)(void *ctx, const void *buf, int n);
    i64 (*now)(void);
    char *(*read_file)(const char *path, size_t *len);
    bool (*write_file)(const char *path, const char *data, size_t len);
} BridgeIO;

// Runs until the browser goes away. dir: the app's folder. Returns 0.
// max_rounds > 0 stops after that many half-second rounds (for the tests).
int bridge_host(const char *dir, const BridgeIO *io, int max_rounds);

// One message as the browser reads it: four bytes of length, then the JSON.
// Returns the bytes written into out.
int bridge_frame(const char *json, unsigned char *out, int cap);
// The message the host sends for a given state file (null: no file) at time now.
int bridge_host_message(const char *state, i64 now, char *out, int cap);

#ifndef _WIN32
// The host over stdin and stdout (Mac, and Linux for the tests).
int bridge_host_stdio(const char *dir, i64 (*now)(void), char *(*read_file)(const char *, size_t *), bool (*write_file)(const char *, const char *, size_t));
#endif
