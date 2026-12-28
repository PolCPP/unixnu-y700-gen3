#!/usr/bin/env python3
# Turns the OPPO Pad Mini project's OPDUnlock (BSD-2-Clause-Patent) in original/ into the one for the TB321FU in src/. Repeatable; stops when a place is not found.
import re, pathlib, shutil, sys
here = pathlib.Path(__file__).parent; src = here / 'src'
shutil.rmtree(src, ignore_errors=True); shutil.copytree(here / 'original', src)
for gone in ('Probe', 'tests', 'OPDIdleDisplayMonitor.h', 'OPDIdleDisplayMonitor.mm', 'OPDIdleDisplayPreferences.h', 'OPDIdleDisplayStatus.h', 'build_and_install.sh'):
    p = src / gone
    shutil.rmtree(p) if p.is_dir() else p.unlink(missing_ok=True)

class File:
    def __init__(s, name): s.p = src / name; s.t = s.p.read_text()
    def swap(s, old, new, n=1):
        if s.t.count(old) != n: sys.exit(f'{s.p.name}: {s.t.count(old)} times, wanted {n}: {old[:70]!r}')
        s.t = s.t.replace(old, new)
    def cut(s, first, last, new='', keep_last=True):
        a = s.t.find(first); b = s.t.find(last, a + len(first))
        if a < 0 or b < 0: sys.exit(f'{s.p.name}: no cut {first[:60]!r} .. {last[:60]!r}')
        s.t = s.t[:a] + new + s.t[b if keep_last else b + len(last):]
    def save(s): s.p.write_text(s.t)

# ---- the screen: English, our panel's size ----
f = File('Plugin/OPDPinPadView.swift')
for old, new in {
    'label: "空格"': 'label: "space"',
    '保险库不可用，请使用系统密码登录': 'The PIN is not available. Use your password.',
    '错误次数过多，请使用系统密码登录以重置': 'Too many wrong tries. Use your password.',
    '至少连接 4 个点': 'Connect at least 4 dots',
    '系统密码错误，请重试': 'Wrong password. Try again.',
    '系统密码已更新，请用系统密码登录并在 OPDTouchControl 重新同步': 'Your password has changed. Use it here, then set the PIN again in PIN Lock.',
    '保险库异常，已自动切换至系统密码': 'The PIN is not available. Use your password.',
    '解锁服务未能识别锁屏程序，请用系统密码登录': 'The PIN is not available. Use your password.',
    '错误次数过多，已强制切换至系统密码': 'Too many wrong tries. Use your password.',
    '已锁定，请 \\(cdRem) 秒后重试': 'Locked. Try again in \\(cdRem) s.',
    '验证失败，还剩 \\(triesLeft) 次机会': 'Wrong. Tries left: \\(triesLeft)',
    '验证失败，请重试': 'Wrong. Try again.',
    '已解锁，正在进入桌面...': 'Unlocked',
    '绘制手势（隐私模式）': 'Draw your pattern (hidden)',
    '绘制手势解锁': 'Draw your pattern',
    '输入 macOS 登录密码': 'Your password',
    'title: "手势解锁"': 'title: "Pattern"',
    'title: "PIN 解锁"': 'title: "PIN"',
    '返回 PIN': 'Back to PIN', '返回手势': 'Back to pattern',
    'title: "使用系统密码"': 'title: "Use password"',
}.items(): f.swap(old, new)
f.swap('已锁定，请 \\(cooldownSec) 秒后重试', 'Locked. Try again in \\(cooldownSec) s.', 2)
f.swap('Always-available "使用系统密码"', 'Always-available "Use password"')
f.swap('"zh_CN"', '"en_US"'); f.swap('"M月d日 EEEE"', '"EEEE, MMMM d"')
f.swap('var username: String = "macos"', 'var username: String = ""')
f.swap('1680.0 / shortSide', '1600.0 / shortSide'); f.swap('1680 px native', '1600 px native')
f.swap('''    var body: some View {
        GeometryReader { geo in
            let isLandscape''', '''    // Drawn as if the short side had 800 points and then scaled: the login window may run without the doubling of the desktop.
    var body: some View {
        GeometryReader { outer in
            let k = max(0.5, min(outer.size.width, outer.size.height) / 800)
            screen.frame(width: outer.size.width / k, height: outer.size.height / k).scaleEffect(k).frame(width: outer.size.width, height: outer.size.height)
        }
    }

    private var screen: some View {
        GeometryReader { geo in
            let isLandscape''')
f.save()
if re.search(r'[\u4e00-\u9fff]', f.t): sys.exit('Chinese left in the screen')

# ---- the login plug-in: no turning or resizing (the system keeps both for the login window), a sign of life for the helper ----
f = File('Plugin/OPDUnlockMechanism.mm')
f.swap('#include "Opd2515OrientProto.h"\n', '')
f.swap('OPPO Pad Mini (OPD2515)', 'TB321FU, after the OPPO Pad Mini project')
f.cut('typedef CGError (*SLSSetDisplayRotationFn)', 'NSRect currentBuiltinDisplayFrame(void) {', '''CGDirectDisplayID resolveBuiltinDisplayID(void) {
    CGDirectDisplayID ids[16] = {};
    uint32_t count = 0u;
    if (CGGetOnlineDisplayList(16u, ids, &count) == kCGErrorSuccess) {
        for (uint32_t i = 0u; i < count; ++i) if (CGDisplayIsBuiltin(ids[i])) return ids[i];
    }
    return CGMainDisplayID();
}

''')
f.swap('NSMakeRect(0, 0, 672, 1008)', 'NSMakeRect(0, 0, 1280, 800)')
f.swap('''    bool touchAcquired;
    DisplayAlignState targetDisplayState;
    uint32_t realignRetries;
    uint32_t scaleRealignRetries;
''', '''    dispatch_source_t __strong alive;   // tells the helper every 10 s that the screen is there
''')
f.cut('static void releaseTouchAsync(', 'static void teardownUnlockWindow(', '''static void stopAlive(OPDUnlockMechCtx *m) {
    if (!m || !m->alive) return;
    dispatch_source_cancel(m->alive);
    m->alive = nil;
}

''')
f.swap('''    // Release touch mode asynchronously so main-thread SetResult(Allow) never blocks on daemon mutex.
    releaseTouchAsync(m);
''', '    stopAlive(m);\n')
f.swap('releaseTouchAsync(m);', 'stopAlive(m);', 2)
f.swap('"已解锁，正在进入桌面..."', '"Unlocked"')
f.cut('    // 1. Acquire direct touch mode', '    // 2. Fetch initial status JSON')
f.swap(r'\"username\":\"macos\"', r'\"username\":\"\"')
f.cut('    // Parse persisted desktop display alignment state', '    NSString *initialJson =')
f.cut('        // 3. Strictly align loginwindow', '        NSRect scrFrame =')
f.swap('        NSScreen *scr = [NSScreen mainScreen] ?: [[NSScreen screens] firstObject];\n\n', '\n')
f.swap('std::string user = "macos";', 'std::string user;')
f.swap('[username UTF8String] : "macos";', '[username UTF8String] : "";')
f.cut('            CGDirectDisplayID d = resolveBuiltinDisplayID();\n            uint32_t curDeg', '            NSRect f = currentBuiltinDisplayFrame();')
f.cut('            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{\n                std::string resp;\n                daemonRpc("{\\"cmd\\":\\"apply_kernel_rot', '        }];\n\n        [NSApp activate')
f.cut('        pluginLog("UI SHOWN', '    });\n\n    return errAuthorizationSuccess;', '''        dispatch_source_t alive = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0));
        dispatch_source_set_timer(alive, DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC, NSEC_PER_SEC);
        dispatch_source_set_event_handler(alive, ^{
            std::string resp;
            daemonRpc("{\\"cmd\\":\\"alive\\"}", resp);
        });
        dispatch_resume(alive);
        m->alive = alive;
        pluginLog("UI SHOWN scr=%s", [NSStringFromRect(scrFrame) UTF8String]);
''')
f.swap('    m->touchAcquired = false;\n', '')
f.swap('win.level = NSScreenSaverWindowLevel + 10;', 'win.level = std::max<NSInteger>(NSScreenSaverWindowLevel + 10, CGShieldingWindowLevel() + 1);   // above the shield of a locked desktop')
f.swap('''        dispatch_resume(alive);
''', '''        dispatch_resume(alive);
        for (int s : {1, 4, 12}) dispatch_after(dispatch_time(DISPATCH_TIME_NOW, s * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            OPDUnlockWindow *w = weakWin;
            if (w) pluginLog("after %d s: visible %d key %d level %ld scr=%s", s, (w.occlusionState & NSWindowOcclusionStateVisible) != 0, w.isKeyWindow, (long)w.level, [NSStringFromRect(w.frame) UTF8String]);
        });
''')
f.swap('static void stopAlive(OPDUnlockMechCtx *m) {', '''// A locked desktop hides every window except those in spaces above the lock's own (300); the login window needs none of this.
static void raiseAboveLock(NSWindow *w) {
    NSDictionary *s = CFBridgingRelease(CGSessionCopyCurrentDictionary());
    if (![s[@"CGSSessionScreenIsLocked"] boolValue]) return;
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
    if (!h) return;
    auto connection = (int (*)(void))dlsym(h, "SLSMainConnectionID");
    auto create = (int (*)(int, int, CFDictionaryRef))dlsym(h, "SLSSpaceCreate");
    auto level = (int (*)(int, int, int))dlsym(h, "SLSSpaceSetAbsoluteLevel");
    auto show = (int (*)(int, CFArrayRef))dlsym(h, "SLSShowSpaces");
    auto add = (int (*)(int, int, CFArrayRef, int))dlsym(h, "SLSSpaceAddWindowsAndRemoveFromSpaces");
    if (!connection || !create || !level || !show || !add) { pluginLog("above the lock: functions missing"); return; }
    const int c = connection();
    static int space = 0;
    if (!space) space = create(c, 1, nullptr);
    const int a = level(c, space, 400), b = show(c, (__bridge CFArrayRef)@[@(space)]), d = add(c, space, (__bridge CFArrayRef)@[@(w.windowNumber)], 7);
    pluginLog("above the lock: space %d level %d show %d add %d", space, a, b, d);
}

static void stopAlive(OPDUnlockMechCtx *m) {''')
f.swap('''        [win orderFrontRegardless];
''', '''        [win orderFrontRegardless];
        raiseAboveLock(win);
''')
f.save()

# ---- shared parts: the tablet's own account, no touch pad mode, no writing of the display settings ----
f = File('OPDUnlockSystem.h')
f.swap('#import <IOKit/hid/IOHIDManager.h>\n', ''); f.swap('#include "Opd2515TouchGesture.h"\n', '#include <pwd.h>\n')
f.cut('// -----------------------------------------------------------------------------\n// Root IOKit HID kDevControl', '} // namespace opd_unlock_sys')
f.cut('// Sync macOS system-wide /Library/Preferences/com.apple.windowserver.displays.plist', 'inline bool runTask(')
f.swap('static constexpr const char *kPluginBundle ', '''static constexpr const char *kTrialPath           = "/Library/Application Support/org.unixnu.OPDUnlock/trial";   // see watchLogin()
static constexpr const char *kRescuePath          = "/Library/Application Support/org.unixnu.OPDUnlock/rescued";
static constexpr const char *kPluginBundle ''')
f.swap('inline std::string getHardwareUuid() {', '''// The tablet's own account: the first person's.
inline std::string firstUser() {
    struct passwd *p = getpwuid(501);
    return p && p->pw_name ? p->pw_name : "";
}

inline std::string getHardwareUuid() {''')
f.swap('const std::string &username = "macos"', 'const std::string &username = firstUser()')
f.swap('setAutoLogin(true, "macos")', 'setAutoLogin(true)')
f.swap('inline bool isAuthDbEnabled() {', 'inline bool isAuthDbEnabled(NSString *right = @"system.login.screensaver") {')
f.swap('@[@"authorizationdb", @"read", @"system.login.console"]', '@[@"authorizationdb", @"read", right]')
f.swap('inline bool enableAuthDb(std::string &errMsg) {', '''// The lock of the running desktop (the right system.login.screensaver) goes to our screen; the start of the tablet (system.login.console) only with
// atStart. Not by switching to the login window as in the original: on this tablet the picture does not come back from there.
inline bool enableAuthDb(std::string &errMsg, bool atStart) {''')
f.swap('''        NSString *bakPath = [NSString stringWithFormat:@"%s/system.login.console.plist", kBackupDir];
        NSData *bakData = [NSData dataWithContentsOfFile:bakPath];''', '''        NSMutableDictionary *lock = [NSMutableDictionary dictionaryWithContentsOfFile:@(screensaverBak.c_str())];
        if (!lock[@"rule"]) { errMsg = "unexpected backup of system.login.screensaver"; return false; }
        [lock removeObjectForKey:@"rule"];
        lock[@"class"] = @"evaluate-mechanisms";
        lock[@"mechanisms"] = @[@(kPluginMechanism), @"builtin:authenticate,privileged"];
        lock[@"shared"] = @NO;
        lock[@"tries"] = @10000;
        NSData *lockXml = [NSPropertyListSerialization dataWithPropertyList:lock format:NSPropertyListXMLFormat_v1_0 options:0 error:nil];
        if (!lockXml || !runTask(@"/usr/bin/security", @[@"authorizationdb", @"write", @"system.login.screensaver"], lockXml, nil)) {
            errMsg = "security authorizationdb write system.login.screensaver failed";
            return false;
        }
        // Without this macOS shows its own lock screen and never asks the right (2 = SecurityAgent and its plug-ins).
        if (!runTask(@"/usr/bin/defaults", @[@"write", @"/Library/Preferences/com.apple.loginwindow", @"screenUnlockMode", @"-int", @"2"], nil, nil)) {
            errMsg = "screenUnlockMode";
            return false;
        }

        NSString *bakPath = [NSString stringWithFormat:@"%s/system.login.console.plist", kBackupDir];
        NSData *bakData = [NSData dataWithContentsOfFile:bakPath];''')
f.swap('        [mechs replaceObjectAtIndex:idx withObject:@(kPluginMechanism)];', '        if (atStart) [mechs replaceObjectAtIndex:idx withObject:@(kPluginMechanism)];')
f.cut('        // Disable AutoLogin so cold boot lands', '        return isAuthDbEnabled();\n', '        if (!setAutoLogin(!atStart)) { errMsg = "autologin"; return false; }\n')
f.save()

f = File('OPDUnlockCore.h')
f.swap('/Applications/OPDTouchControl.app/Contents/MacOS/OPDTouchControl', '/Applications/PIN Lock.app/Contents/MacOS/pin-lock')
f.swap('r.controlCentre = program == kControlCentreProgram;', '''const std::string data = "/System/Volumes/Data";   // macOS names an app by either path
    r.controlCentre = program == kControlCentreProgram || program == data + kControlCentreProgram;''')
f.save()

# ---- the helper ----
f = File('opd-unlockd.mm')
for line in ('#include "OPDIdleDisplayMonitor.h"\n', '#include "OPDIdleDisplayPreferences.h"\n', 'HidTouchModeGuard gHidGuard;\n', '    startIdleDisplayMonitor();\n',
             '    resp += idleDisplayFields();\n'): f.swap(line, '')
# The guard against macOS's own loop at the login window (sound's audiomxd and configd, 64 % and 48 % of a core with us) stays as it is.
f.cut('std::string idleDisplayFields() {', 'std::string buildStatusJson() {')
f.cut('    resp += ",\\"displayStatePresent', '    resp += "}";')
f.cut('std::string buildDisplayStateJson() {', 'std::string errJson(')
f.swap('    DisplayAlignState dst;\n    bool dstPresent = loadDisplayState(dst);\n', '')
f.swap('env.username : "macos"', 'env.username : firstUser()')
f.swap('    resp += ",\\"forceNativePassword\\":" + jsonBool(dec.forceNativePassword);\n', '    resp += ",\\"forceNativePassword\\":" + jsonBool(dec.forceNativePassword);\n    resp += ",\\"trial\\":" + jsonBool(access(kTrialPath, F_OK) == 0);\n    resp += ",\\"rescued\\":" + jsonBool(access(kRescuePath, F_OK) == 0);\n')
f.cut('    if (cmd == "claim_idle_lock") {', '    std::lock_guard<std::mutex> lock(gStateMutex);', '''    if (peer.may.lockScreen) gAlive = CLOCK_NOW();
    if (cmd == "claim_lock") {   // only from the desktop; a double press counts once
        static std::atomic<int64_t> last{-1000};
        NSString *who = CFBridgingRelease(SCDynamicStoreCopyConsoleUser(nullptr, nullptr, nullptr));
        const int64_t now = CLOCK_NOW();
        int64_t was = last;
        if (!who.length || [who isEqualToString:@"loginwindow"] || now - was < 1 || !last.compare_exchange_strong(was, now)) return errJson("not_now");
        os_log(OS_LOG_DEFAULT, "[opd-unlockd] claim_lock by pid %d", peer.pid);
        return "{\\"ok\\":true}";
    }
    if (cmd == "alive") return "{\\"ok\\":true}";
''')
f.cut('    if (cmd == "get_display_state") {', '    if (cmd == "try_boot_autologin") {')
f.cut('    if (cmd == "touch_acquire") {', '    if (cmd == "verify_pin" || cmd == "verify_pattern") {')
f.cut('    {\n        DisplayAlignState bootDst;', '    unlink(kSockPath);')
f.swap('''        std::string err;
        if (!enableAuthDb(err)) return errJson("enable_authdb_failed", err);
''', '''        bool ask = true;   // for the PIN when the tablet starts
        (void)json_detail::findJsonBool(req, "atStart", ask);
        std::string err;
        unlink(kRescuePath);
        if (!enableAuthDb(err, ask)) return errJson("enable_authdb_failed", err);
''')
f.swap('gRunning = 1;\n', '''gRunning = 1;

int64_t CLOCK_NOW() { return static_cast<int64_t>(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000000000ull); }   // seconds awake
std::atomic<int64_t> gAlive{0};   // when the lock screen last spoke
''')
f.swap('#include <cstring>\n', '#include <atomic>\n#include <cstring>\n')
f.swap('} // namespace\n\nint main() {', '''int64_t idleSeconds() {
    io_service_t hid = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOHIDSystem"));
    NSNumber *ns = CFBridgingRelease(IORegistryEntryCreateCFProperty(hid, CFSTR("HIDIdleTime"), kCFAllocatorDefault, 0));
    IOObjectRelease(hid);
    return [ns isKindOfClass:NSNumber.class] ? ns.longLongValue / 1000000000 : 0;
}

bool desktopLocked() {
    io_registry_entry_t root = IORegistryGetRootEntry(kIOMainPortDefault);
    NSArray *users = CFBridgingRelease(IORegistryEntryCreateCFProperty(root, CFSTR("IOConsoleUsers"), kCFAllocatorDefault, 0));
    IOObjectRelease(root);
    if (![users isKindOfClass:NSArray.class]) return false;
    for (NSDictionary *u in users) if ([u[@"kCGSSessionOnConsoleKey"] boolValue] && [u[@"CGSSessionScreenIsLocked"] boolValue]) return true;
    return false;
}

// Nobody may be locked out: when the tablet is locked, somebody uses it and our screen gives no sign of life for 2 minutes, the system's own login comes back
// (a password screen). While the file `trial` is there, also after 10 minutes without a successful unlock, and then the tablet logs in by itself again.
void watchLogin() {
    int64_t since = 0, tried = 0, quiet = 0;   // seconds in which somebody used the tablet
    while (gRunning) {
        sleep(5);
        @autoreleasepool {
            uid_t uid = 0;
            NSString *who = CFBridgingRelease(SCDynamicStoreCopyConsoleUser(nullptr, &uid, nullptr));
            const int64_t now = CLOCK_NOW();
            if (who.length && ![who isEqualToString:@"loginwindow"] && !desktopLocked()) { since = 0; continue; }
            if (!since) { since = now; tried = quiet = 0; }
            if (idleSeconds() >= 60) continue;   // nobody is trying: a tablet lying there locked stays locked
            tried += 5;
            quiet = now - gAlive > 25 ? quiet + 5 : 0;
            const bool trial = access(kTrialPath, F_OK) == 0;
            if (!opd_unlock::mustRescue(tried, quiet, trial)) continue;
            std::lock_guard<std::mutex> lock(gStateMutex);
            if (!isAuthDbEnabled()) { tried = quiet = 0; continue; }
            std::string err;
            const bool ok = disableAuthDb(trial, err);
            os_log(OS_LOG_DEFAULT, "[opd-unlockd] rescue: %lld s at the login window, %lld s silent, trial %d: %d %{public}s", tried, quiet, trial, ok, err.c_str());
            writeTextFileAtomic(kRescuePath, std::to_string(time(nullptr)) + " " + std::to_string(tried) + " " + std::to_string(quiet) + "\\n", 0644);
            (void)runTask(@"/usr/bin/killall", @[@"-9", @"SecurityAgent", @"SecurityAgentHelper-arm64"], nil, nil);
            tried = quiet = 0;
        }
    }
}

} // namespace

int main() {''')
f.swap('    while (gRunning) {\n        int cfd', '    std::thread(watchLogin).detach();\n    while (gRunning) {\n        int cfd')
f.swap('    std::thread(watchLogin).detach();\n', '    gAudioSpinGuard.start();\n    std::thread(watchLogin).detach();\n')
f.save()

f = File('OPDUnlockCore.h')
f.swap('// PIN and pattern attempts count towards the lockout', '''// Seconds somebody used the locked tablet, seconds of it without a word from our screen, first days of use? See watchLogin().
inline bool mustRescue(int64_t atLogin, int64_t silent, bool trial) {
    return (atLogin >= 120 && silent >= 120) || (trial && atLogin >= 600);
}

// PIN and pattern attempts count towards the lockout''')
f.save()

f = File('OPDUnlockSystem.h')
f.swap('''        NSString *bakConsole = [NSString''', '''        (void)runTask(@"/usr/bin/defaults", @[@"delete", @"/Library/Preferences/com.apple.loginwindow", @"screenUnlockMode"], nil, nil);
        NSString *bakConsole = [NSString''')
f.save()

f = File('opd-unlock-ctl.mm')
f.swap('if (!enableAuthDb(err)) {', 'if (!enableAuthDb(err, !keepAuto)) {')
f.swap('env.username.c_str() : "macos"', 'env.username.c_str() : firstUser().c_str()'); f.swap('setAutoLogin(true, "macos")', 'setAutoLogin(true)'); f.swap('argv[3] : "macos"', 'argv[3] : firstUser()')
f.save()
f = File('restore_authdb.sh')
f.cut('if [ "$MODE" = "remote" ]; then', '# --- Local (on tablet) execution ---')
f.swap('restore_one "system.login.console" "$CONSOLE_BAK"\n', '/usr/bin/defaults delete /Library/Preferences/com.apple.loginwindow screenUnlockMode 2>/dev/null || true\nrestore_one "system.login.console" "$CONSOLE_BAK"\n')
f.swap('autoLoginUser -string "macos"', 'autoLoginUser -string "$(id -un 501)"'); f.swap('autoLoginUser=macos', 'autoLoginUser')
f.save()
print('adapted')
