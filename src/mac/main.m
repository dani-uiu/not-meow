// Not Meow on a Mac: the main window, the menu bar icon, and the cat that lies on
// top of the apps you said you would not open while you still have things to do.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <ServiceManagement/ServiceManagement.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../plat.h"
#include "../bridge.h"
#include "../update.h"
#include <spawn.h>
#include <crt_externs.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>

static bool running = true;

// ---- small platform pieces -----------------------------------------------------------
uint32_t plat_ticks(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}
i64 plat_now(void) { return (i64)time(0); }
void plat_sleep(int ms) { usleep((useconds_t)ms * 1000); }
void plat_random(uint8_t *out, int n) { arc4random_buf(out, (size_t)n); }
int plat_ui_lang(void) {
    NSString *l = NSLocale.preferredLanguages.firstObject;
    return l && [l hasPrefix:@"es"] ? 2 : 1;
}
static char data_dir[1024];
const char *plat_data_dir(void) {
    if (data_dir[0]) return data_dir;
    const char *env = getenv("NOTMEOW_DIR");
    NSString *d = env && env[0] ? @(env)
        : [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"Not Meow"];
    [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
    strncpy(data_dir, d.fileSystemRepresentation, sizeof data_dir - 1);
    return data_dir;
}
char *plat_read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0 || n > 64 * 1024 * 1024) { fclose(f); return 0; }
    char *b = malloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, f); fclose(f);
    b[got] = 0;
    if (len) *len = got;
    return b;
}
bool plat_write_file(const char *path, const char *data, size_t len) {
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE *f = fopen(tmp, "wb");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f) ok = fclose(f) == 0 && ok;
    return ok && rename(tmp, path) == 0;
}
bool plat_stat(const char *path, bool *is_dir, i64 *mtime, i64 *size) {
    struct stat s;
    if (stat(path, &s)) return false;
    if (is_dir) *is_dir = S_ISDIR(s.st_mode);
    if (mtime) *mtime = (i64)s.st_mtime;
    if (size) *size = (i64)s.st_size;
    return true;
}
void plat_open_url(const char *url) {
    if (strncmp(url, "https://", 8) && strncmp(url, "http://", 7)) return;
    NSURL *u = [NSURL URLWithString:@(url)];
    if (u) [NSWorkspace.sharedWorkspace openURL:u];
}
const char *plat_browser(void) {
    static char out[16]; static bool done;
    if (done) return out;
    done = true;
    NSURL *app = [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:[NSURL URLWithString:@"https://example.com"]];
    NSString *bid = app ? [[NSBundle bundleWithURL:app].bundleIdentifier lowercaseString] : nil;
    if (!bid) return out;
    static const char *map[][2] = {
        { "com.google.chrome", "chrome" }, { "com.microsoft.edgemac", "edge" }, { "com.brave.browser", "brave" },
        { "org.mozilla.firefox", "firefox" }, { "com.operasoftware.opera", "opera" }, { "com.vivaldi.vivaldi", "vivaldi" },
        { "company.thebrowser.browser", "arc" }, { "com.apple.safari", "safari" },
    };
    for (size_t i = 0; i < sizeof map / sizeof *map; i++)
        if (!strncmp(bid.UTF8String, map[i][0], strlen(map[i][0]))) { snprintf(out, sizeof out, "%s", map[i][1]); break; }
    return out;
}
char *plat_clipboard(void) {
    NSString *s = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
    return s ? strdup(s.UTF8String) : 0;
}
const char *plat_self_id(void) {
    NSString *b = NSBundle.mainBundle.bundleIdentifier;
    return b ? b.UTF8String : "dev.daniui.notmeow";
}

// The browsers look for the extension's helper in their own NativeMessagingHosts
// folders. Only browsers that are installed (their folder exists) get the file.
void plat_bridge_register(void) {
    NSString *exe = NSBundle.mainBundle.executablePath;
    if (!exe || [exe containsString:@"/AppTranslocation/"]) return;   // run from a quarantined copy: the path will change
    char js[4096];
    NSString *home = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support"];
    NSArray *chromes = @[ @"Google/Chrome", @"Google/Chrome Beta", @"Google/Chrome Canary", @"Chromium",
                          @"BraveSoftware/Brave-Browser", @"Microsoft Edge", @"Vivaldi", @"Arc/User Data" ];
    for (int ff = 0; ff < 2; ff++) {
        int n = bridge_manifest(exe.fileSystemRepresentation, ff, js, sizeof js);
        if (n <= 0 || n >= (int)sizeof js) continue;
        NSArray *list = ff ? @[ @"Mozilla" ] : chromes;
        for (NSString *b in list) {
            NSString *dir = [home stringByAppendingPathComponent:b];
            BOOL isdir = NO;
            if (![NSFileManager.defaultManager fileExistsAtPath:dir isDirectory:&isdir] || !isdir) continue;
            NSString *hosts = [dir stringByAppendingPathComponent:@"NativeMessagingHosts"];
            [NSFileManager.defaultManager createDirectoryAtPath:hosts withIntermediateDirectories:YES attributes:nil error:nil];
            NSString *f = [hosts stringByAppendingPathComponent:@BRIDGE_NAME ".json"];
            size_t len = 0; char *have = plat_read_file(f.fileSystemRepresentation, &len);
            if (!have || len != (size_t)n || memcmp(have, js, len)) plat_write_file(f.fileSystemRepresentation, js, (size_t)n);
            free(have);
        }
    }
}

// macOS 13 and later keep a list of login items; older ones read a launch agent.
static NSString *agent(void) { return [NSHomeDirectory() stringByAppendingPathComponent:@"Library/LaunchAgents/dev.daniui.notmeow.plist"]; }
void plat_autostart(bool on) {
    if (@available(macOS 13, *)) {
        NSError *err = nil;
        BOOL ok = on ? [SMAppService.mainAppService registerAndReturnError:&err] : [SMAppService.mainAppService unregisterAndReturnError:&err];
        if (ok || !on) { [NSFileManager.defaultManager removeItemAtPath:agent() error:nil]; if (ok) return; }
    }
    if (!on) { [NSFileManager.defaultManager removeItemAtPath:agent() error:nil]; return; }
    NSString *exe = NSBundle.mainBundle.executablePath;
    if (!exe) return;
    NSDictionary *plist = @{ @"Label": @"dev.daniui.notmeow", @"ProgramArguments": @[ exe, @"--login" ], @"RunAtLoad": @YES, @"LimitLoadToSessionType": @"Aqua" };
    [NSFileManager.defaultManager createDirectoryAtPath:agent().stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    [plist writeToFile:agent() atomically:YES];
}

// ---- apps ---------------------------------------------------------------------------------
static bool shell_app(NSString *bid) {
    return [bid isEqualToString:@"com.apple.finder"] || [bid isEqualToString:@"com.apple.dock"] || [bid isEqualToString:@"com.apple.loginwindow"]
        || [bid isEqualToString:@"com.apple.systemuiserver"] || [bid isEqualToString:@"com.apple.controlcenter"];
}
int plat_running_apps(AppRef *out, int cap) {
    int n = 0;
    for (NSRunningApplication *a in NSWorkspace.sharedWorkspace.runningApplications) {
        if (n >= cap) break;
        if (a.activationPolicy != NSApplicationActivationPolicyRegular || !a.bundleIdentifier || a.processIdentifier == getpid()) continue;
        if (shell_app(a.bundleIdentifier)) continue;
        strncpy(out[n].id, a.bundleIdentifier.UTF8String, sizeof out[n].id - 1); out[n].id[sizeof out[n].id - 1] = 0;
        NSString *name = a.localizedName ?: a.bundleIdentifier;
        strncpy(out[n].name, name.UTF8String, sizeof out[n].name - 1); out[n].name[sizeof out[n].name - 1] = 0;
        n++;
    }
    return n;
}
bool plat_app_from_path(const char *path, AppRef *out) {
    NSBundle *b = [NSBundle bundleWithPath:@(path)];
    if (!b || !b.bundleIdentifier) return false;
    NSString *name = [b objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: [b objectForInfoDictionaryKey:@"CFBundleName"]
                   ?: @(path).lastPathComponent.stringByDeletingPathExtension;
    strncpy(out->id, b.bundleIdentifier.UTF8String, sizeof out->id - 1); out->id[sizeof out->id - 1] = 0;
    strncpy(out->name, name.UTF8String, sizeof out->name - 1); out->name[sizeof out->name - 1] = 0;
    return true;
}

// ---- asking the network -------------------------------------------------------------------
static NSMutableDictionary<NSNumber *, NSArray *> *answers;
static NSURLSession *session;
static int next_req = 1;
static int http_start(const char *method, const char *url, const char *bearer, const char *body, bool file) {
    NSURL *u = [NSURL URLWithString:@(url)];
    if (!u) return 0;
    if (!session) {
        NSURLSessionConfiguration *c = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        c.timeoutIntervalForRequest = 20; c.timeoutIntervalForResource = 120;
        c.URLCache = nil; c.HTTPCookieStorage = nil;
        session = [NSURLSession sessionWithConfiguration:c];
        answers = [NSMutableDictionary new];
    }
    NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:u];
    [r setValue:file ? @"application/octet-stream" : @"application/json" forHTTPHeaderField:@"Accept"];
    [r setValue:@"NotMeow/" NM_VERSION forHTTPHeaderField:@"User-Agent"];
    if (method) r.HTTPMethod = @(method);
    if (body) { [r setValue:@"application/json" forHTTPHeaderField:@"Content-Type"]; r.HTTPBody = [NSData dataWithBytes:body length:strlen(body)]; }
    if (bearer && bearer[0]) [r setValue:[NSString stringWithFormat:@"Bearer %s", bearer] forHTTPHeaderField:@"Authorization"];
    int id;
    @synchronized (answers) { id = next_req++; }
    NSNumber *key = @(id);
    NSURLSessionDataTask *t = [session dataTaskWithRequest:r completionHandler:^(NSData *data, NSURLResponse *resp, NSError *err) {
        int status = err ? 0 : (int)((NSHTTPURLResponse *)resp).statusCode;
        @synchronized (answers) { answers[key] = @[ @(status), err || !data ? NSData.data : data ]; }
    }];
    [t resume];
    return id;
}
int plat_http_get(const char *url, const char *bearer) { return http_start("GET", url, bearer, 0, false); }
int plat_http_download(const char *url) { return http_start("GET", url, 0, 0, true); }
int plat_http_send(const char *method, const char *url, const char *bearer, const char *body) { return http_start(method, url, bearer, body, false); }
bool plat_http_take(int id, HttpResp *out) {
    NSArray *a;
    @synchronized (answers) { a = answers[@(id)]; if (a) [answers removeObjectForKey:@(id)]; }
    if (!a) return false;
    out->status = [a[0] intValue];
    NSData *d = a[1];
    out->body = 0; out->len = 0;
    if (out->status) { out->body = malloc(d.length + 1); memcpy(out->body, d.bytes, d.length); out->body[d.length] = 0; out->len = d.length; }
    return true;
}

// ---- pictures ---------------------------------------------------------------------------------
static CGImageRef image_of(const Canvas *c) {
    size_t n = (size_t)c->w * c->h * 4;
    CFMutableDataRef data = CFDataCreateMutable(NULL, (CFIndex)n);
    CFDataSetLength(data, (CFIndex)n);
    u32 *dst = (u32 *)CFDataGetMutableBytePtr(data);
    for (size_t i = 0; i < (size_t)c->w * c->h; i++) {              // straight alpha to premultiplied
        u32 v = c->px[i], a = v >> 24;
        dst[i] = a == 255 || !a ? (a ? v : 0) : a << 24 | (((v >> 16 & 255) * a / 255) << 16) | (((v >> 8 & 255) * a / 255) << 8) | ((v & 255) * a / 255);
    }
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    static CGColorSpaceRef cs; if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef img = CGImageCreate(c->w, c->h, 8, 32, c->w * 4, cs, kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst, prov, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov); CFRelease(data);
    return img;
}
static void show_in(CALayer *l, const Canvas *c) {
    CGImageRef img = image_of(c);
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    l.contents = (__bridge id)img;
    [CATransaction commit];
    CGImageRelease(img);
}
static void pixel_layer(NSView *v) {
    v.wantsLayer = YES;
    v.layer.magnificationFilter = kCAFilterNearest;
    v.layer.contentsGravity = kCAGravityResize;
    v.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
}

// ---- the main window ----------------------------------------------------------------------------
static NSWindow *main_win;
static Canvas art, cat_art, card_art;
static Input in;
static int S = 2;
static bool main_dirty = true;

// The main window has no title bar: the app draws its own band, minimize and close buttons.
@interface MainWindow : NSWindow @end
@implementation MainWindow
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
@end

@interface MainView : NSView @end
@implementation MainView
- (instancetype)initWithFrame:(NSRect)r {
    if ((self = [super initWithFrame:r])) {
        pixel_layer(self);
        [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:self userInfo:nil]];
    }
    return self;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }
- (void)at:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    in.mx = (int)(p.x / S); in.my = (int)(p.y / S); main_dirty = true;
}
- (void)mouseMoved:(NSEvent *)e { [self at:e]; }
- (void)mouseDragged:(NSEvent *)e { [self at:e]; }
- (void)mouseExited:(NSEvent *)e { (void)e; if (!in.down) in.mx = in.my = -1; main_dirty = true; }
- (void)mouseDown:(NSEvent *)e {
    [self at:e];
    if (app_drag_ok(in.mx, in.my)) { [self.window performWindowDragWithEvent:e]; return; }   // the empty band moves the window
    in.down = in.pressed = true;
}
- (void)mouseUp:(NSEvent *)e { [self at:e]; in.down = false; }
- (void)scrollWheel:(NSEvent *)e {
    // trackpads move with the finger; a mouse wheel moves 20 pixels a line. Keep the part under a pixel.
    static double rest;
    rest += e.hasPreciseScrollingDeltas ? e.scrollingDeltaY / S : e.scrollingDeltaY * 20;
    int whole = (int)rest; rest -= whole;
    in.wheel += whole; main_dirty = true;
}
static void add_text(const char *u8) {
    size_t have = strlen(in.text), add = strlen(u8);
    if (have + add < sizeof in.text) memcpy(in.text + have, u8, add + 1);
}
- (BOOL)performKeyEquivalent:(NSEvent *)e {
    if (!(e.modifierFlags & NSEventModifierFlagCommand) || self.window != main_win) return NO;
    NSString *k = e.charactersIgnoringModifiers.lowercaseString;
    if ([k isEqualToString:@"v"]) {
        char *c = plat_clipboard();
        if (c) { for (char *p = c; *p; p++) if (*p == '\r' || *p == '\n' || *p == '\t') *p = ' '; add_text(c); free(c); main_dirty = true; }
        return YES;
    }
    if ([k isEqualToString:@"w"]) { plat_hide_main(); return YES; }
    if ([k isEqualToString:@"m"]) { plat_minimize_main(); return YES; }
    return NO;
}
- (void)keyDown:(NSEvent *)e {
    main_dirty = true;
    NSString *s = e.characters;
    if (!s.length) return;
    unichar ch = [s characterAtIndex:0];
    if (ch == 0x7F || ch == NSDeleteFunctionKey) { in.key = KEY_BACK; return; }
    if (ch == '\r' || ch == 3) { in.key = KEY_ENTER; return; }
    if (ch == '\t' || ch == 25) { in.key = KEY_TAB; return; }
    if (ch == 27) { in.key = KEY_ESC; return; }
    if (ch == NSUpArrowFunctionKey) { in.key = KEY_UP; return; }
    if (ch == NSDownArrowFunctionKey) { in.key = KEY_DOWN; return; }
    if (ch == NSLeftArrowFunctionKey) { in.key = KEY_LEFT; return; }
    if (ch == NSRightArrowFunctionKey) { in.key = KEY_RIGHT; return; }
    if (ch < 32 || (ch >= 0xF700 && ch <= 0xF8FF)) return;          // other function keys
    if (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) return;
    add_text(s.UTF8String);
}
@end

@interface MainDelegate : NSObject <NSWindowDelegate> @end
@implementation MainDelegate
- (BOOL)windowShouldClose:(NSWindow *)w { [w orderOut:nil]; app_save_now(); return NO; }
@end
static MainDelegate *main_delegate;

static void size_main(void) {
    NSScreen *sc = main_win.screen ?: NSScreen.mainScreen;
    CGFloat room = sc.visibleFrame.size.height - 60;
    S = APP_H * 2 <= room ? 2 : 1;
    [main_win setContentSize:NSMakeSize(APP_W * S, APP_H * S)];
}
void plat_hide_main(void) { [main_win orderOut:nil]; app_save_now(); }
void plat_minimize_main(void) { [main_win miniaturize:nil]; }
void plat_show_main(void) {
    if (!main_win.visible) { size_main(); [main_win center]; }
    [NSApp activateIgnoringOtherApps:YES];
    [main_win makeKeyAndOrderFront:nil];
    main_dirty = true;
}
void plat_quit(void) { running = false; }
bool plat_main_visible(void) { return main_win.visible && !main_win.miniaturized; }

// ---- notifications ----------------------------------------------------------------------------
@interface NoteDelegate : NSObject <UNUserNotificationCenterDelegate> @end
@implementation NoteDelegate
// Show it even while our own window is in front.
- (void)userNotificationCenter:(UNUserNotificationCenter *)c willPresentNotification:(UNNotification *)n
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done {
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList | UNNotificationPresentationOptionSound);
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)c didReceiveNotificationResponse:(UNNotificationResponse *)r
         withCompletionHandler:(void (^)(void))done {
    if ([r.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier])
        dispatch_async(dispatch_get_main_queue(), ^{ plat_show_main(); });
    done();
}
@end
// The first one makes macOS ask for permission; after that it answers by itself. Without
// permission, or outside a real .app, nothing happens.
void plat_notify(const char *title, const char *text) {
    if (!NSBundle.mainBundle.bundleIdentifier) return;
    static NoteDelegate *delegate;                                // the center does not keep it
    UNMutableNotificationContent *c = [UNMutableNotificationContent new];
    c.title = @(title); c.body = @(text); c.sound = UNNotificationSound.defaultSound;
    i64 asked = plat_now();
    @try {
        UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
        if (!delegate) delegate = [NoteDelegate new];
        center.delegate = delegate;
        [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                              completionHandler:^(BOOL granted, NSError *error) {
            if (!granted || plat_now() - asked > 20) return;      // allowed too late: the minutes it says are no longer true
            [center addNotificationRequest:[UNNotificationRequest requestWithIdentifier:@"notice" content:c trigger:nil] withCompletionHandler:nil];
        }];
    } @catch (NSException *e) { (void)e; }
}

// ---- new versions ---------------------------------------------------------------------------
// The zip is opened next to the app, the app is swapped for the new one, the new one starts
// and waits for this one to close, and then clears what was left.
static NSString *bundle_path(void) {
    NSString *b = NSBundle.mainBundle.bundlePath;
    return [b hasSuffix:@".app"] ? b : nil;
}
bool plat_update_place_ok(void) {
    NSString *b = bundle_path();
    if (!b || [b containsString:@"/AppTranslocation/"]) return false;   // still opened from Downloads, in quarantine
    NSString *dir = b.stringByDeletingLastPathComponent;
    return access(dir.fileSystemRepresentation, W_OK) == 0 && access(b.fileSystemRepresentation, W_OK) == 0;
}
static int run_wait(const char *path, char *const argv[]) {
    pid_t pid; int st = 0;
    if (posix_spawn(&pid, path, 0, 0, argv, *_NSGetEnviron())) return -1;
    while (waitpid(pid, &st, 0) < 0) if (errno != EINTR) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
bool plat_install_update(const char *data, size_t len) {
    NSString *b = bundle_path();
    if (!b || !data || len < 1024 || data[0] != 'P' || data[1] != 'K' || !plat_update_place_ok()) return false;
    NSFileManager *fm = NSFileManager.defaultManager;
    NSString *stage = [b.stringByDeletingLastPathComponent stringByAppendingPathComponent:[NSString stringWithFormat:@".notmeow-update-%d", getpid()]];
    [fm removeItemAtPath:stage error:nil];
    if (![fm createDirectoryAtPath:stage withIntermediateDirectories:NO attributes:nil error:nil]) return false;
    NSString *zip = [stage stringByAppendingPathComponent:@"new.zip"];
    if (![[NSData dataWithBytes:data length:len] writeToFile:zip atomically:NO]) { [fm removeItemAtPath:stage error:nil]; return false; }
    char *dargs[] = { "ditto", "-x", "-k", (char *)zip.fileSystemRepresentation, (char *)stage.fileSystemRepresentation, 0 };
    NSString *neu = [stage stringByAppendingPathComponent:@"Not Meow.app"];
    NSString *exe = [neu stringByAppendingPathComponent:@"Contents/MacOS/NotMeow"];
    if (run_wait("/usr/bin/ditto", dargs) != 0 || access(exe.fileSystemRepresentation, X_OK) != 0) { [fm removeItemAtPath:stage error:nil]; return false; }
    NSString *old = [stage stringByAppendingPathComponent:@"old.app"];
    if (rename(b.fileSystemRepresentation, old.fileSystemRepresentation)) { [fm removeItemAtPath:stage error:nil]; return false; }
    if (rename(neu.fileSystemRepresentation, b.fileSystemRepresentation)) {
        rename(old.fileSystemRepresentation, b.fileSystemRepresentation); [fm removeItemAtPath:stage error:nil];
        return false;
    }
    char pid[16]; snprintf(pid, sizeof pid, "%d", getpid());
    NSString *bin = [b stringByAppendingPathComponent:@"Contents/MacOS/NotMeow"];
    bool show = main_win.visible;
    pid_t child; int ok;
    if (getenv("NOTMEOW_DIR")) {      // tests and builds point to their own folder: start the program itself so it keeps that
        char *args[] = { "NotMeow", "--updated", pid, show ? "--show" : 0, 0 };
        ok = posix_spawn(&child, bin.fileSystemRepresentation, 0, 0, args, *_NSGetEnviron());
    } else {
        char *args[] = { "open", "-n", (char *)b.fileSystemRepresentation, "--args", "--updated", pid, show ? "--show" : 0, 0 };
        ok = posix_spawn(&child, "/usr/bin/open", 0, 0, args, *_NSGetEnviron());
    }
    if (ok) {                                                       // put the old one back
        rename(b.fileSystemRepresentation, neu.fileSystemRepresentation);
        rename(old.fileSystemRepresentation, b.fileSystemRepresentation);
        [fm removeItemAtPath:stage error:nil];
        return false;
    }
    return true;
}
// Started by the old version: wait for it to close, then clear what it left.
static void after_update(pid_t old_pid) {
    for (int i = 0; i < 200 && old_pid > 0 && kill(old_pid, 0) == 0; i++) usleep(100000);
    NSString *b = bundle_path();
    if (!b) return;
    NSString *dir = b.stringByDeletingLastPathComponent;
    for (NSString *f in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil])
        if ([f hasPrefix:@".notmeow-update-"]) [NSFileManager.defaultManager removeItemAtPath:[dir stringByAppendingPathComponent:f] error:nil];
}
static bool updated_now, show_after_update;
static void frame_main(void) {
    if (!main_win.visible || main_win.miniaturized) return;
    app_frame(&art, &in);
    in.pressed = false; in.wheel = 0; in.key = 0; in.text[0] = 0;
    show_in(main_win.contentView.layer, &art);
    if (in.mx >= 0 && main_win.keyWindow) [(app_hand_cursor() ? NSCursor.pointingHandCursor : NSCursor.arrowCursor) set];
    main_dirty = false;
}

void plat_choose_path(int purpose, bool folder) {
    dispatch_async(dispatch_get_main_queue(), ^{
        NSOpenPanel *p = NSOpenPanel.openPanel;
        p.canChooseDirectories = folder; p.canChooseFiles = !folder; p.allowsMultipleSelection = NO;
        if (purpose == 3) {                                       // P_APP in app.c: only programs
            p.directoryURL = [NSURL fileURLWithPath:@"/Applications"];
            p.allowedContentTypes = @[ UTTypeApplicationBundle ];
            p.treatsFilePackagesAsDirectories = NO;
        }
        [NSApp activateIgnoringOtherApps:YES];
        if ([p runModal] == NSModalResponseOK && p.URL) { app_chosen(purpose, p.URL.fileSystemRepresentation); main_dirty = true; }
    });
}

// ---- the cat on blocked windows --------------------------------------------------------------
// Each covered window gets a veil (a dim sheet with a note in the middle) and the
// cat lying on its top edge, both kept just in front of it. The veil leaves the
// title bar and the edges free, so you can still close, minimize, move and resize
// the window. Only what is inside stays hidden.
static NSRunningApplication *covered_app(int slot);
@interface Veil : NSWindow { @public int slot; } @end
@implementation Veil
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return NO; }
- (void)keyDown:(NSEvent *)e { (void)e; }                       // typing goes nowhere
// Command-Q quits the covered app; Command-W, -M and -H put it away.
- (BOOL)performKeyEquivalent:(NSEvent *)e {
    NSEventModifierFlags f = e.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
    NSString *k = e.charactersIgnoringModifiers.lowercaseString;
    if (f == NSEventModifierFlagCommand && k.length == 1) {
        NSRunningApplication *a = covered_app(slot);
        unichar ch = [k characterAtIndex:0];
        if (a && ch == 'q') [a terminate];
        else if (a && (ch == 'w' || ch == 'm' || ch == 'h')) [a hide];
    }
    return YES;
}
@end
@interface CatPanel : NSPanel @end
@implementation CatPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

typedef struct {
    bool used, seen, veil_up;
    CGWindowID target; pid_t pid;
    CGRect at;
    Cat k;
    int cs;
} CoverInfo;
#define COVERS 24
static CoverInfo cover[COVERS];
static Veil *veil_win[COVERS];
static CatPanel *cat_win[COVERS];
static NSView *card_view[COVERS];
static NSStatusItem *tray;

@interface PokeView : NSView { @public int slot; } @end
@implementation PokeView
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }
- (void)mouseDown:(NSEvent *)e {
    (void)e;
    if (cover[slot].used) cat_poke(&cover[slot].k, plat_ticks());
    app_poked();
}
- (void)resetCursorRects { [self addCursorRect:self.bounds cursor:NSCursor.pointingHandCursor]; }
@end

static CGFloat main_h(void) { return NSScreen.screens.count ? NSScreen.screens[0].frame.size.height : 0; }
static NSRect to_cocoa(CGRect r) { return NSMakeRect(r.origin.x, main_h() - r.origin.y - r.size.height, r.size.width, r.size.height); }

static NSMutableDictionary<NSNumber *, NSString *> *bundle_of_pid;
static NSString *app_of(pid_t pid) {
    if (!bundle_of_pid) bundle_of_pid = [NSMutableDictionary new];
    NSString *b = bundle_of_pid[@(pid)];
    if (!b) {
        b = [NSRunningApplication runningApplicationWithProcessIdentifier:pid].bundleIdentifier ?: @"";
        bundle_of_pid[@(pid)] = b;
    }
    return b;
}

static NSRunningApplication *covered_app(int slot) {
    if (slot < 0 || slot >= COVERS || !cover[slot].used) return nil;
    return [NSRunningApplication runningApplicationWithProcessIdentifier:cover[slot].pid];
}
// The veil's cloth: the outline colour (contorno) with a faint grid of darker dots (sombra).
static NSColor *cloth(void) {
    static NSColor *made;
    if (made) return made;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:12 pixelsHigh:12 bitsPerSample:8 samplesPerPixel:4
                                                                      hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:12 * 4 bitsPerPixel:32];
    unsigned char *px = rep.bitmapData;
    for (int y = 0; y < 12; y++) for (int x = 0; x < 12; x++) {
        bool dot = (y < 2 && x < 2) || (y >= 6 && y < 8 && x >= 6 && x < 8);
        unsigned char *p = px + (y * 12 + x) * 4;
        p[0] = dot ? 0x34 : 0x54; p[1] = dot ? 0x28 : 0x3A; p[2] = dot ? 0x3A : 0x42; p[3] = 255;   // sombra dots on contorno
    }
    NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(12, 12)];
    [img addRepresentation:rep];
    made = [NSColor colorWithPatternImage:img];
    return made;
}

static void card_show(int i) {
    app_card(&card_art);
    show_in(card_view[i].layer, &card_art);
}
static void cover_draw_cat(int i) {
    cat_draw(&cat_art, &cover[i].k);
    show_in(cat_win[i].contentView.layer, &cat_art);
}
static void cover_place(int i, CGRect r) {
    CoverInfo *c = &cover[i];
    c->at = r;
    // the title bar stays free (the traffic lights, and tabs in apps that draw their own),
    // and a few points at the sides and the bottom so the edges can still be dragged
    CGFloat gap = 28, side = 4;
    if (gap > r.size.height / 3) gap = r.size.height / 3;
    NSRect v = to_cocoa(CGRectMake(r.origin.x + side, r.origin.y + gap, r.size.width - 2 * side, r.size.height - gap - side));
    if (c->veil_up) {
        [veil_win[i] setFrame:v display:NO];
        int s = c->cs;
        while (s > 1 && (CARD_W * s > v.size.width - 16 || CARD_H * s > v.size.height - 16)) s--;
        bool fits = CARD_W * s <= v.size.width && CARD_H * s <= v.size.height;
        card_view[i].hidden = !fits;
        card_view[i].frame = NSMakeRect((v.size.width - CARD_W * s) / 2, (v.size.height - CARD_H * s) / 2, CARD_W * s, CARD_H * s);
    }
    // the cat: on the top edge, two thirds across, or just inside if the edge is under the menu bar
    int cw = CAT_W * c->cs, ch = CAT_H * c->cs, edge = CAT_EDGE * c->cs;
    NSScreen *scr = NSScreen.mainScreen;
    for (NSScreen *s in NSScreen.screens) if (NSPointInRect(NSMakePoint(NSMidX(v), NSMidY(v)), s.frame)) { scr = s; break; }
    CGFloat work_top = main_h() - NSMaxY(scr.visibleFrame);             // in top-left coordinates
    CGFloat line = r.origin.y;
    if (line - edge < work_top) line = work_top + edge;
    CGFloat x = r.origin.x + r.size.width * 2 / 3 - cw / 2.0;
    if (x + cw > CGRectGetMaxX(r)) x = CGRectGetMaxX(r) - cw;
    if (x < r.origin.x + 80) x = r.origin.x + 80;                     // off the close, minimize and zoom buttons
    if (x + cw > CGRectGetMaxX(r)) x = CGRectGetMaxX(r) - cw;
    [cat_win[i] setFrame:to_cocoa(CGRectMake(x, line - edge, cw, ch)) display:NO];
}
static void cover_stack(int i) {
    CoverInfo *c = &cover[i];
    if (c->veil_up) {
        [veil_win[i] orderWindow:NSWindowAbove relativeTo:(NSInteger)c->target];
        [cat_win[i] orderWindow:NSWindowAbove relativeTo:veil_win[i].windowNumber];
    } else [cat_win[i] orderWindow:NSWindowAbove relativeTo:(NSInteger)c->target];
}
static void make_windows(int i) {
    if (veil_win[i]) return;
    Veil *v = [[Veil alloc] initWithContentRect:NSMakeRect(0, 0, 10, 10) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    v.releasedWhenClosed = NO; v.hasShadow = NO; v.opaque = NO;
    v.backgroundColor = cloth();
    v->slot = i;
    v.alphaValue = 0.93;
    v.collectionBehavior = NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorFullScreenAuxiliary;
    PokeView *pv = [[PokeView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)]; pv->slot = i;
    pv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    v.contentView = pv;
    NSView *card = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, CARD_W, CARD_H)];
    pixel_layer(card);
    [pv addSubview:card];
    veil_win[i] = v; card_view[i] = card;

    CatPanel *k = [[CatPanel alloc] initWithContentRect:NSMakeRect(0, 0, CAT_W, CAT_H) styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    k.releasedWhenClosed = NO; k.hasShadow = NO; k.opaque = NO; k.backgroundColor = NSColor.clearColor;
    k.hidesOnDeactivate = NO; k.becomesKeyOnlyIfNeeded = YES;
    k.collectionBehavior = NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorFullScreenAuxiliary;
    PokeView *kv = [[PokeView alloc] initWithFrame:NSMakeRect(0, 0, CAT_W, CAT_H)]; kv->slot = i;
    pixel_layer(kv);
    kv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    k.contentView = kv;
    cat_win[i] = k;
}
static void cover_new(CGWindowID wid, pid_t pid, CGRect r) {
    int i = 0;
    while (i < COVERS && cover[i].used) i++;
    if (i == COVERS) return;
    make_windows(i);
    CoverInfo *c = &cover[i];
    memset(c, 0, sizeof *c);
    c->used = c->seen = c->veil_up = true; c->target = wid; c->pid = pid; c->cs = 2;
    cat_start(&c->k, plat_ticks());
    cover_place(i, r);
    card_show(i);
    cover_draw_cat(i);
    cover_stack(i);
}
static void cover_free(int i) { [veil_win[i] orderOut:nil]; [cat_win[i] orderOut:nil]; cover[i].used = false; }
static void cover_end(int i, bool at_once) {
    if (cover[i].veil_up) { [veil_win[i] orderOut:nil]; cover[i].veil_up = false; }
    if (at_once) cover_free(i); else cat_leave(&cover[i].k, plat_ticks());
}

// Take the keyboard away from a covered app that just came to the front.
static void take_focus(void) {
    // not while a mouse button is down: you may be dragging the title bar, resizing,
    // or pressing close or minimize, and that should finish first
    if (NSEvent.pressedMouseButtons) return;
    NSRunningApplication *f = NSWorkspace.sharedWorkspace.frontmostApplication;
    if (!f || f.processIdentifier == getpid()) return;
    for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].veil_up && cover[i].pid == f.processIdentifier) {
        [NSApp activateIgnoringOtherApps:YES];
        cover_stack(i);
        [veil_win[i] makeKeyWindow];
        return;
    }
}

static bool blocking_now;
static void scan(void) {
    blocking_now = app_blocking();
    for (int i = 0; i < COVERS; i++) cover[i].seen = false;
    NSArray *list = @[];
    if (blocking_now) {
        CFArrayRef a = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
        if (a) list = CFBridgingRelease(a);
    }
    pid_t me = getpid();
    NSUInteger idx = 0;
    for (NSDictionary *d in list) {
        idx++;
        pid_t pid = [d[(id)kCGWindowOwnerPID] intValue];
        if (pid == me || [d[(id)kCGWindowLayer] intValue] != 0 || [d[(id)kCGWindowAlpha] doubleValue] < .05) continue;
        CGRect b;
        if (!CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)d[(id)kCGWindowBounds], &b) || b.size.width < 120 || b.size.height < 80) continue;
        // a sheet or dialog sitting inside a bigger window of the same app (like "save before closing?") stays usable
        bool inner = false;
        for (NSDictionary *o in list) {
            if (o == d || [o[(id)kCGWindowOwnerPID] intValue] != pid || [o[(id)kCGWindowLayer] intValue] != 0) continue;
            CGRect ob;
            if (CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)o[(id)kCGWindowBounds], &ob) && CGRectContainsRect(ob, b) && !CGRectEqualToRect(ob, b)) { inner = true; break; }
        }
        if (inner) continue;
        NSString *bid = app_of(pid);
        if (!bid.length || shell_app(bid) || !app_blocks(bid.UTF8String)) continue;
        CGWindowID wid = [d[(id)kCGWindowNumber] unsignedIntValue];
        int found = -1;
        for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].target == wid) found = i;
        if (found < 0) { cover_new(wid, pid, b); continue; }
        CoverInfo *c = &cover[found];
        if (!c->veil_up) continue;
        c->seen = true;
        if (!CGRectEqualToRect(b, c->at)) cover_place(found, b);
        // the window right in front of the target should be our veil
        NSDictionary *front = idx >= 2 ? list[idx - 2] : nil;
        if (!front || [front[(id)kCGWindowNumber] integerValue] != veil_win[found].windowNumber) cover_stack(found);
    }
    for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].veil_up && !cover[i].seen) cover_end(i, true);
    take_focus();
    static uint32_t last_card;
    if (plat_ticks() - last_card > 5000) { last_card = plat_ticks(); for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].veil_up) card_show(i); }
    // the menu bar icon says how things stand
    static int was = -1;
    int state = !blocking_now ? 0 : 1;
    for (int i = 0; i < COVERS; i++) if (cover[i].used && cover[i].veil_up) state = 2;
    if (state != was) {
        was = state;
        NSImage *img = [NSImage imageNamed:state == 2 ? @"status_bloqueando" : state == 1 ? @"status_libre" : @"status_dormido"];
        img.template = YES; img.size = NSMakeSize(16, 16);
        tray.button.image = img;
        bool es = plat_ui_lang() == 2;
        tray.button.toolTip = state == 2 ? (es ? @"Not Meow: tapando" : @"Not Meow: covering") : state == 1 ? (es ? @"Not Meow: vigilando" : @"Not Meow: watching") : (es ? @"Not Meow: libre" : @"Not Meow: free");
    }
}
static bool animate_cats(void) {
    bool any = false; uint32_t now = plat_ticks();
    for (int i = 0; i < COVERS; i++) {
        if (!cover[i].used) continue;
        any = true;
        if (cat_step(&cover[i].k, now)) {
            if (cover[i].k.gone) { cover_free(i); continue; }
            cover_draw_cat(i);
        }
    }
    return any;
}

// ---- the app ---------------------------------------------------------------------------------------
@interface App : NSObject <NSApplicationDelegate> {
    uint32_t next_tick, next_scan, next_frame;
    bool hidden;
}
@end
@implementation App
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    (void)n;
    NSArray<NSString *> *args = NSProcessInfo.processInfo.arguments;
    for (NSUInteger i = 0; i < args.count; i++) {
        if ([args[i] isEqualToString:@"--login"]) hidden = true;
        if ([args[i] isEqualToString:@"--updated"] && i + 1 < args.count) { after_update((pid_t)args[i + 1].intValue); updated_now = true; hidden = true; }
        if ([args[i] isEqualToString:@"--show"]) show_after_update = true;
    }
    art = canvas_new(APP_W, APP_H); cat_art = canvas_new(CAT_W, CAT_H); card_art = canvas_new(CARD_W, CARD_H);
    in.mx = in.my = -1;

    main_win = [[MainWindow alloc] initWithContentRect:NSMakeRect(0, 0, APP_W * 2, APP_H * 2)
                                             styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskMiniaturizable
                                               backing:NSBackingStoreBuffered defer:NO];
    main_win.hasShadow = YES;
    main_win.title = @"Not Meow";
    main_win.releasedWhenClosed = NO;
    main_delegate = [MainDelegate new];
    main_win.delegate = main_delegate;
    MainView *v = [[MainView alloc] initWithFrame:NSMakeRect(0, 0, APP_W * 2, APP_H * 2)];
    main_win.contentView = v;
    [main_win makeFirstResponder:v];

    tray = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    NSImage *img = [NSImage imageNamed:@"status_libre"]; img.template = YES; img.size = NSMakeSize(16, 16);
    tray.button.image = img;
    bool es = plat_ui_lang() == 2;
    NSMenu *m = [NSMenu new];
    [m addItemWithTitle:es ? @"Abrir Not Meow" : @"Open Not Meow" action:@selector(openMain:) keyEquivalent:@""].target = self;
    [m addItem:NSMenuItem.separatorItem];
    [m addItemWithTitle:es ? @"Salir" : @"Quit" action:@selector(quit:) keyEquivalent:@""].target = self;
    tray.menu = m;

    [NSWorkspace.sharedWorkspace.notificationCenter addObserver:self selector:@selector(activated:) name:NSWorkspaceDidActivateApplicationNotification object:nil];

    app_init();
    if (updated_now) app_updated();
    size_main();
    [main_win center];
    if (!hidden || show_after_update) plat_show_main();
    [self tick];
}
- (void)activated:(NSNotification *)n {
    NSRunningApplication *a = n.userInfo[NSWorkspaceApplicationKey];
    if (blocking_now && a.bundleIdentifier && app_blocks(a.bundleIdentifier.UTF8String)) { scan(); take_focus(); }
}
- (void)openMain:(id)s { (void)s; plat_show_main(); }
- (void)quit:(id)s { (void)s; if (app_wants_quit()) running = false; }
- (BOOL)applicationShouldHandleReopen:(NSApplication *)a hasVisibleWindows:(BOOL)v { (void)a; (void)v; plat_show_main(); return NO; }
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)a {
    (void)a;
    if (!running) return NSTerminateNow;
    return app_wants_quit() ? NSTerminateNow : NSTerminateCancel;     // Cmd+Q, or logging out
}
- (void)applicationWillTerminate:(NSNotification *)n { (void)n; app_save_now(); }
- (void)tick {
    uint32_t t = plat_ticks();
    if ((int32_t)(t - next_tick) >= 0) { next_tick = t + 100; app_tick(); }
    if ((int32_t)(t - next_scan) >= 0) { next_scan = t + 250; scan(); }
    bool cats = animate_cats();
    bool shown = main_win.visible && !main_win.miniaturized;
    if (shown && ((int32_t)(t - next_frame) >= 0 || main_dirty)) { next_frame = t + (main_win.keyWindow ? 33 : 250); frame_main(); }
    if (!running) { app_save_now(); [NSApp terminate:nil]; return; }
    double wait = shown || cats ? 1 / 30.0 : 0.1;
    NSTimer *timer = [NSTimer timerWithTimeInterval:wait target:self selector:@selector(tick) userInfo:nil repeats:NO];
    timer.tolerance = wait / 10;
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}
@end

int main(int argc, const char **argv) {
    for (int i = 1; i < argc; i++) if (bridge_is_host_arg(argv[i])) {   // started by a browser for the extension
        @autoreleasepool { return bridge_host_stdio(plat_data_dir(), plat_now, plat_read_file, plat_write_file); }
    }
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--selftest")) {   // for the automatic build: talk to a pretend Canvas
        @autoreleasepool { return app_selftest(argv[i + 1]); }
    }
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--groups-selftest")) {   // for the automatic build: the groups
        @autoreleasepool { return app_groups_selftest(argv[i + 1]); }
    }
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--update-selftest")) {   // for the automatic build: replace ourselves
        @autoreleasepool { return app_update_selftest(argv[i + 1]); }
    }
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        app.activationPolicy = NSApplicationActivationPolicyAccessory;          // no Dock icon: it lives in the menu bar
        static App *delegate; delegate = [App new];
        app.delegate = delegate;
        [app run];
    }
    return 0;
}
