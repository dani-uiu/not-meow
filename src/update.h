// New versions: asking GitHub which release is the newest, and checking that a
// download is the very file that was uploaded there. The platform does the rest
// (plat_install_update). Nothing here talks to the network by itself.
#pragma once
#include "nm.h"

#define NM_VERSION "0.4.0"
#define UPDATE_API "https://api.github.com/repos/dani-uiu/not-meow/releases/latest"
#define UPDATE_FILES "https://github.com/dani-uiu/not-meow/releases/download/"
#define UPDATE_PAGES "https://github.com/dani-uiu/not-meow/releases/"
#define UPDATE_EVERY (24 * 3600)

#ifdef _WIN32
#define UPDATE_ASSET "NotMeow.exe"
#else
#define UPDATE_ASSET "NotMeow-mac.zip"
#endif

// "v0.2.10" vs "0.3": <0, 0 or >0, number by number. Anything that is not a number ends it.
int version_cmp(const char *a, const char *b);
// Same major and minor number ("0.3.0" and "v0.3.2"): the extension and the app go together.
bool version_same_series(const char *a, const char *b);

typedef struct {
    char version[32];          // "0.3.1", without the v
    char page[300];            // the release's own page, to open in the browser
    char file[600];            // where the download for this computer is ("" if it has none)
    char sha256[65];           // what GitHub says the file's SHA-256 is, in hex ("" if it does not say)
    i64 size;
} UpdateInfo;

enum { UPD_SAME, UPD_NEWER, UPD_NO_NET, UPD_ODD };
// The answer to UPDATE_API. asset: the file this computer needs. current: our own version.
// files: where downloads may come from (UPDATE_FILES; the self test uses its pretend server).
int update_read(int status, const char *body, const char *asset, const char *current, const char *files, UpdateInfo *out);
// Can the app install it by itself? It needs the file and its fingerprint.
bool update_installable(const UpdateInfo *u);
// Is this download exactly what GitHub has?
bool update_matches(const UpdateInfo *u, const void *data, size_t len);

void sha256(const void *data, size_t n, uint8_t out[32]);
