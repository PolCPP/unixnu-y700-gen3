// SPDX-License-Identifier: BSD-2-Clause-Patent
// The programs behind the panel: the touch keyboard, PIN Lock's agent, and plugins. They are launchd jobs of their own, which the panel only registers. So launchd
// brings back a part that crashed, a crash of the panel takes nothing with it, and macOS sees each part as itself: its permissions do not
// change when the panel does. launchd knows a label only once, so no part can run twice, whoever starts it.
import AppKit

enum Place {
    static let home = FileManager.default.homeDirectoryForCurrentUser
    static let support = home.appending(path: "Library/Application Support/Tablet Controls")
    static let parts = support.appending(path: "Parts"), addons = support.appending(path: "Add-ons"), lock = support.appending(path: "lock"), removed = support.appending(path: "Removed")
    static let keyboard = "local.touch-keyboard", pin = "local.pinlock.agent"
    static let driver = "/Library/GPUBundles/NativeAdrenoMetal.bundle/Contents/MacOS/NativeAdrenoMetal"
}

enum Launchd {
    nonisolated(unsafe) static var tool = "/bin/launchctl"               // the tests put another one here
    private static var domain: String { "gui/\(getuid())" }
    @discardableResult static func run(_ arguments: [String]) -> (code: Int32, text: String) {
        let p = Process(), out = Pipe()
        p.executableURL = URL(filePath: tool)
        p.arguments = arguments
        p.standardOutput = out
        p.standardError = FileHandle.nullDevice
        do { try p.run() } catch { return (-1, "") }
        let data = out.fileHandleForReading.readDataToEndOfFile()
        p.waitUntilExit()
        return (p.terminationStatus, String(decoding: data, as: UTF8.self))
    }
    static func known(_ job: String) -> Bool { run(["print", "\(domain)/\(job)"]).code == 0 }
    static func running(_ job: String) -> Bool { let now = run(["print", "\(domain)/\(job)"]); return now.code == 0 && isRunning(now.text) }
    static func isRunning(_ text: String) -> Bool { pid(text) != nil }
    static func pid(_ text: String) -> pid_t? { text.components(separatedBy: "\n\tpid = ").dropFirst().first.flatMap { pid_t($0.prefix { $0.isNumber }) } }
    static func pid(of job: String) -> pid_t? { pid(run(["print", "\(domain)/\(job)"]).text) }
    /// Does the job run, and is it the program its launchd file names? "" or what is wrong.
    static func trouble(_ job: String, _ plist: URL) -> String {
        guard let wanted = (NSDictionary(contentsOf: plist)?["ProgramArguments"] as? [String])?.first else { return "\(job): \(plist.path) names no program" }
        guard let pid = pid(run(["print", "\(domain)/\(job)"]).text) else { return "\(job) does not run" }
        var path = [CChar](repeating: 0, count: 4096)
        guard proc_pidpath(pid, &path, UInt32(path.count)) > 0 else { return "\(job): its program has just ended" }
        let now = URL(filePath: String(cString: path)).resolvingSymlinksInPath().path
        if now == URL(filePath: wanted).resolvingSymlinksInPath().path || isScript(wanted) && words(of: pid).contains(wanted) { return "" }
        return "\(job) runs from \(now), not from \(wanted)"
    }
    /// A script's program is its shell (for macOS /bin/bash, when it asks for /bin/sh), and the script itself is one of the words the shell was started with.
    private static func isScript(_ path: String) -> Bool {
        guard let file = FileHandle(forReadingAtPath: path) else { return false }
        defer { try? file.close() }
        return (try? file.read(upToCount: 2)) == Data("#!".utf8)
    }
    /// The words a program was started with; macOS tells them of one's own programs. In the answer: how many, the program's path, zeros, the words, the environment.
    private static func words(of pid: pid_t) -> [String] {
        var ask = [CTL_KERN, KERN_PROCARGS2, pid], size = 0
        guard sysctl(&ask, 3, nil, &size, nil, 0) == 0, size > 4 else { return [] }
        var all = [UInt8](repeating: 0, count: size)
        guard sysctl(&ask, 3, &all, &size, nil, 0) == 0, size > 4 else { return [] }
        let count = Int(all.withUnsafeBytes { $0.loadUnaligned(as: Int32.self) })
        let rest = all[4..<size].drop { $0 != 0 }.drop { $0 == 0 }
        return rest.split(separator: 0, omittingEmptySubsequences: false).prefix(max(0, count)).map { String(decoding: $0, as: UTF8.self) }
    }
    /// nil: all right. A job that quit by itself is known but not running, and is started.
    @discardableResult static func start(_ job: String, _ plist: URL) -> String? {
        if known(job) {
            if !running(job) { run(["kickstart", "\(domain)/\(job)"]) }
            return nil
        }
        for wait in [0, 0.5, 1.5] {                                   // right after a stop launchd may still be busy with the old one
            Thread.sleep(forTimeInterval: wait)
            if run(["bootstrap", domain, plist.path]).code == 0 || known(job) { return nil }
        }
        return "\(job) does not start"
    }
    /// The same job, its program new.
    static func restart(_ job: String, _ plist: URL) -> String? {
        if !known(job) { return start(job, plist) }
        return run(["kickstart", "-k", "\(domain)/\(job)"]).code == 0 ? nil : "\(job) does not start again"
    }
    static func stop(_ job: String) { if known(job) { run(["bootout", "\(domain)/\(job)"]) } }
}

enum Parts {
    static func plist(_ job: String) -> URL { Place.parts.appending(path: job + ".plist") }
    static func there(_ job: String) -> Bool { FileManager.default.fileExists(atPath: plist(job).path) }
    static func off(_ store: UserDefaults) -> Set<String> { Set(store.stringArray(forKey: "AddOnsOff") ?? []) }

    /// Before anything else at each start, the keyboard first.
    static func startAll(_ store: UserDefaults) {
        if there(Place.keyboard), let trouble = startKeyboard() { NSLog("%@", trouble) }
        if there(Place.pin), let trouble = Launchd.start(Place.pin, plist(Place.pin)) { NSLog("%@", trouble) }
        for one in addons() where !off(store).contains(one.id) { if let trouble = Launchd.start(one.job, agent(one)) { NSLog("%@", trouble) } }
    }
    /// Without its icon: there is one in the menu bar, the panel's. A program reads that setting only when it starts.
    static func startKeyboard() -> String? {
        let late = !KeyboardTalk.iconHidden() && Launchd.running(Place.keyboard)
        if !KeyboardTalk.iconHidden() { KeyboardTalk.hideIcon() }
        return late ? Launchd.restart(Place.keyboard, plist(Place.keyboard)) : Launchd.start(Place.keyboard, plist(Place.keyboard))
    }
    static func agent(_ one: AddOn) -> URL { Place.addons.appending(path: one.id).appending(path: "agent.plist") }
    static func tiles(_ store: UserDefaults) -> Set<String> { Set(store.stringArray(forKey: "AddOnTiles") ?? []) }
    static func mark(_ key: String, _ id: String, _ there: Bool, _ store: UserDefaults) {
        var all = Set(store.stringArray(forKey: key) ?? [])
        if there { all.insert(id) } else { all.remove(id) }
        store.set(all.sorted(), forKey: key)
    }
    static func addons() -> [AddOn] {
        AddOn.all(in: Place.addons) { domain, key in
            CFPreferencesAppSynchronize(domain as CFString)
            return CFPreferencesCopyAppValue(key as CFString, domain as CFString)
        }
    }
    /// The plugins and how each is: asked of launchd, and read in its program's own log.
    static func addonsNow(_ store: UserDefaults) -> [AddOn] {
        let off = Self.off(store), tiles = Self.tiles(store)
        return addons().map {
            var one = $0
            one.on = !off.contains(one.id)
            one.running = Launchd.running(one.job)
            one.tile = tiles.contains(one.id)
            if !one.permissions.isEmpty, let text = one.log.flatMap(end) { for i in one.permissions.indices { one.permissions[i].given = AddOn.given(one.permissions[i].name, in: text) } }
            return one
        }
    }
    private static func end(_ path: String) -> String? {
        guard let file = FileHandle(forReadingAtPath: path) else { return nil }
        defer { try? file.close() }
        let size = (try? file.seekToEnd()) ?? 0
        try? file.seek(toOffset: size > 262_144 ? size - 262_144 : 0)
        return (try? file.read(upToCount: 262_144)).map { String(decoding: $0, as: UTF8.self) }
    }
    /// Takes a plugin away: its job ends, then its folder goes to Removed, and its app too when that is the plugin's own (its bundle identifier is the job's label).
    /// Nothing is deleted, and undo.sh looks there. nil: done; else all is as before.
    static func remove(_ one: AddOn, from folder: URL = Place.addons, to removed: URL = Place.removed) -> String? {
        let files = FileManager.default, here = folder.appending(path: one.id), agent = here.appending(path: "agent.plist")
        let known = Launchd.known(one.job), pid = Launchd.pid(of: one.job)
        Launchd.stop(one.job)
        var tries = 0
        while let pid, kill(pid, 0) == 0, tries < 100 { Thread.sleep(forTimeInterval: 0.1); tries += 1 }
        func again(_ text: String) -> String { if known { Launchd.start(one.job, agent) }; return text }
        if tries == 100 { return again("\(one.title) does not stop. It was not removed.") }
        let name = DateFormatter()
        name.locale = Locale(identifier: "en_US_POSIX")
        name.dateFormat = "yyyy-MM-dd-HHmmss"
        let to = removed.appending(path: "\(name.string(from: Date()))-\(UUID().uuidString.prefix(4))")
        var own: URL?
        if let program = one.program, let r = program.range(of: ".app/Contents/MacOS/") {
            let app = URL(filePath: String(program[..<r.lowerBound]) + ".app"), info = NSDictionary(contentsOf: app.appending(path: "Contents/Info.plist"))
            if !app.path.hasPrefix(here.path + "/"), info?["CFBundleIdentifier"] as? String == one.job { own = app }
        }
        do {
            try files.createDirectory(at: to, withIntermediateDirectories: true)
            if let own { try files.moveItem(at: own, to: to.appending(path: own.lastPathComponent)) }
            do { try files.moveItem(at: here, to: to.appending(path: one.id)) } catch {
                if let own { try? files.moveItem(at: to.appending(path: own.lastPathComponent), to: own) }
                throw error
            }
        } catch { return again("\(one.title) could not be removed: \(error.localizedDescription)") }
        return nil
    }
}

/// The touch keyboard: orders by the notification its own program has always listened to. Builds before 2026-12-31 answer nothing, so whether it is shown is read from its window.
/// Whether it may type only macOS and the keyboard itself know; install.sh asks it once, by its own log.
enum KeyboardTalk {
    static func say(_ word: String) {
        DistributedNotificationCenter.default().postNotificationName(.init("org.unixnu.opdkbd.Command"), object: word, userInfo: nil, deliverImmediately: true)
    }
    /// The keys' window is the only one at this level; its handle at the edge and its bubbles are above. While it comes or goes it is partly clear.
    static let level = Int(CGWindowLevelForKey(.assistiveTechHighWindow))
    static func isShown(_ windows: [[String: Any]], _ programs: [pid_t], level: Int = level) -> Bool {
        windows.contains {
            guard let of = $0[kCGWindowOwnerPID as String] as? pid_t, let at = $0[kCGWindowLayer as String] as? Int, let alpha = $0[kCGWindowAlpha as String] as? Double else { return false }
            return programs.contains(of) && at == level && alpha > 0.1
        }
    }
    /// Its handle, when that is at the right edge, as ours: a small window one level above the keys. In AppKit's coordinates; top: the upper end of the first screen.
    static func handle(_ windows: [[String: Any]], _ programs: [pid_t], room: NSRect, top: CGFloat, level: Int = level) -> NSRect? {
        for w in windows {
            guard let of = w[kCGWindowOwnerPID as String] as? pid_t, programs.contains(of), w[kCGWindowLayer as String] as? Int == level + 1, let alpha = w[kCGWindowAlpha as String] as? Double, alpha > 0.1,
                  let box = w[kCGWindowBounds as String] as? NSDictionary, let r = CGRect(dictionaryRepresentation: box), max(r.width, r.height) <= 64 else { continue }
            let here = NSRect(x: r.minX, y: top - r.maxY, width: r.width, height: r.height)
            if room.intersects(here), here.maxX > room.maxX - 40 { return here }
        }
        return nil
    }
    static func windows() -> [[String: Any]] { CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] ?? [] }
    static var programs: [pid_t] { NSRunningApplication.runningApplications(withBundleIdentifier: Place.keyboard).map(\.processIdentifier) }
    static func shown() -> Bool {
        let all = programs
        return !all.isEmpty && isShown(windows(), all)
    }
    /// Its icon in the menu bar. AppKit looks for these when a program makes its first icon, VisibleCC before the older one, and then never draws it. It writes them only when the
    /// program itself shows or hides the icon, which the keyboard does not; it then drops the older one, so that alone missing means nothing.
    static let iconKeys = ["NSStatusItem VisibleCC Item-0", "NSStatusItem Visible Item-0"]
    static func iconHidden(_ read: (String) -> Any?) -> Bool { iconKeys.lazy.compactMap(read).first as? Bool == false }
    static func iconHidden() -> Bool {
        CFPreferencesAppSynchronize(Place.keyboard as CFString)
        return iconHidden { CFPreferencesCopyAppValue($0 as CFString, Place.keyboard as CFString) }
    }
    static func hideIcon() {
        for key in iconKeys { CFPreferencesSetAppValue(key as CFString, kCFBooleanFalse, Place.keyboard as CFString) }
        CFPreferencesAppSynchronize(Place.keyboard as CFString)
    }
    static func settings(_ read: (String) -> Any?) -> Reading.Keyboard {
        func yes(_ key: String) -> Bool { read(key) as? Bool ?? true }
        func number(_ key: String) -> Int { read(key) as? Int ?? 0 }
        return .init(mode: number("KbdFloatingMode"), layout: number("KbdLandscapeLayoutStyle"), automatic: yes("KbdAutoPopupEnabled"), stayAway: yes("KbdSilenceOnExternalKeyboard"),
                     handle: yes("KbdShowEdgeCapsule"), words: yes("KbdQuickTypeEnabled"), clicks: yes("KbdKeySoundEnabled"))
    }
    static func settings() -> Reading.Keyboard {
        CFPreferencesAppSynchronize(Place.keyboard as CFString)
        return settings { CFPreferencesCopyAppValue($0 as CFString, Place.keyboard as CFString) }
    }
}

/// Ray tracing for chosen apps: the graphics driver reads a list of bundle identifiers from the user's global preferences (its RayApps.h).
enum RayList {
    static let key = "NativeMetalRayTracingApps"
    /// Does the installed driver know the list? It then holds the list's name.
    static func supported(_ driver: String = Place.driver) -> Bool {
        guard let data = try? Data(contentsOf: URL(filePath: driver), options: .alwaysMapped) else { return false }
        return data.range(of: Data(key.utf8)) != nil
    }
    static func now() -> [String] {
        CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)
        let value = CFPreferencesCopyValue(key as CFString, kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)
        return value as? [String] ?? (value as? String).map { [$0] } ?? []
    }
    static func changed(_ list: [String], _ id: String, _ on: Bool) -> [String] {
        let rest = list.filter { $0.caseInsensitiveCompare(id) != .orderedSame }
        return on ? rest + [id] : rest
    }
    @discardableResult static func set(_ id: String, _ on: Bool) -> Bool {
        let list = changed(now(), id, on)
        CFPreferencesSetValue(key as CFString, list.isEmpty ? nil : list as CFArray, kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)
        return CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)
    }
    static func reading(_ list: [String], _ installed: [(id: String, name: String)]) -> Reading.Rays {
        var apps = installed.map { app in Reading.Rays.App(id: app.id, name: app.name, on: list.contains { $0.caseInsensitiveCompare(app.id) == .orderedSame }) }
        for id in list where !installed.contains(where: { $0.id.caseInsensitiveCompare(id) == .orderedSame }) { apps.append(.init(id: id, name: id, on: true)) }
        return .init(apps: apps.sorted { $0.on != $1.on ? $0.on : $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending })
    }
    static func installed(_ folders: [URL] = [URL(filePath: "/Applications"), Place.home.appending(path: "Applications")]) -> [(id: String, name: String)] {
        var found: [String: String] = [:]
        func look(_ folder: URL, _ deep: Int) {
            for item in (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.isHiddenKey], options: .skipsHiddenFiles)) ?? [] {
                if item.pathExtension != "app" { if deep > 0, item.hasDirectoryPath { look(item, deep - 1) }; continue }
                guard let info = NSDictionary(contentsOf: item.appending(path: "Contents/Info.plist")), let id = info["CFBundleIdentifier"] as? String,
                      !id.hasPrefix("com.apple."), !id.hasPrefix("local.") else { continue }
                found[id] = item.deletingPathExtension().lastPathComponent
            }
        }
        for folder in folders { look(folder, 1) }
        return found.map { ($0.key, $0.value) }
    }
}
