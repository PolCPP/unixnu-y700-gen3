// SPDX-License-Identifier: BSD-2-Clause-Patent
// Turn Screen: turns the picture when the tablet is held another way, with a lock in Control Center (controls.swift) or, after
// `defaults write local.turnscreen MenuBar -bool true`, in the menu bar: a tap on that icon locks or unlocks, a secondary click opens its menu.
// charge.swift adds a second icon for charging, on a kernel that has those switches.
// Reads the kernel's kern.tb321fu_motion (0, 90, 180, 270; anything else: not known), asks for no permission.
import AppKit
import WidgetKit

let ways = [0, 90, 180, 270]

/// What to do with one reading. Pure, for the test: a turn only on a change, so a turn by hand holds until the tablet is held another way.
struct Turner {
    var locked: Bool
    var last: Int?
    mutating func step(held: Int?) -> Int? {
        guard let held, ways.contains(held), held != last else { return nil }
        last = held
        return locked ? nil : held
    }
    mutating func unlock() { locked = false; last = nil }   // the next reading counts as a change
}

func held() -> Int? {
    var value: Int32 = -1, size = MemoryLayout<Int32>.size
    return sysctlbyname("kern.tb321fu_motion", &value, &size, nil, 0) == 0 ? Int(value) : nil
}

/// The system's own display settings framework; nil when it is not as expected.
final class Screen {
    private let manager: NSObject?
    init() {
        Bundle(path: "/System/Library/PrivateFrameworks/MonitorPanel.framework")?.load()
        manager = (NSClassFromString("MPDisplayMgr") as? NSObject.Type)?.init()
    }
    private var display: NSObject? {
        let all = manager?.value(forKey: "displays") as? [NSObject]
        return all?.first { ($0.value(forKey: "isBuiltIn") as? Bool) == true } ?? all?.first
    }
    var way: Int? { (display?.value(forKey: "orientation") as? NSNumber)?.intValue }
    func turn(to way: Int) {
        guard let display, self.way != way else { return }
        let set = NSSelectorFromString("setOrientation:")
        guard display.responds(to: set), let code = display.method(for: set) else { return }
        unsafeBitCast(code, to: (@convention(c) (NSObject, Selector, Int32) -> Void).self)(display, set, Int32(way))
    }
}

final class App: NSObject, NSApplicationDelegate {
    let item: NSStatusItem? = UserDefaults.standard.bool(forKey: "MenuBar") ? NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength) : nil
    let screen = Screen(), store = UserDefaults.standard, charge = Charge()
    var turner = Turner(locked: UserDefaults.standard.bool(forKey: "Locked"), last: nil)

    func applicationDidFinishLaunching(_: Notification) {
        item?.button?.target = self
        item?.button?.action = #selector(tapped)
        item?.button?.sendAction(on: [.leftMouseUp, .rightMouseUp])
        if turner.locked, let kept = store.object(forKey: "Way") as? Int, ways.contains(kept) { screen.turn(to: kept) }
        show()
        DistributedNotificationCenter.default().addObserver(self, selector: #selector(asked), name: .init("local.turnscreen.ask"), object: nil, suspensionBehavior: .deliverImmediately)
        let timer = Timer(timeInterval: 0.4, repeats: true) { [weak self] _ in
            guard let self, let way = self.turner.step(held: held()) else { return }
            self.screen.turn(to: way)
        }
        timer.tolerance = 0.1
        RunLoop.main.add(timer, forMode: .common)
        charge.start()
    }
    @objc func asked(_ note: Notification) {
        switch note.object as? String {
        case "lock": if !turner.locked { toggle() }
        case "unlock": if turner.locked { toggle() }
        case "turn": quarter(90)
        default: break
        }
    }
    func show() {
        let folder = FileManager.default.homeDirectoryForCurrentUser.appending(path: "Library/Application Support/TurnScreen")   // for the controls
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try? Data((turner.locked ? "locked" : "free").utf8).write(to: folder.appending(path: "state"), options: .atomic)
        ControlCenter.shared.reloadAllControls()
        let text = turner.locked ? "Rotation is locked" : "The screen turns with the tablet"
        item?.button?.image = NSImage(systemSymbolName: turner.locked ? "lock.rotation" : "lock.rotation.open", accessibilityDescription: text)
        item?.button?.toolTip = text
    }
    @objc func tapped() {
        let event = NSApp.currentEvent
        if event?.type == .rightMouseUp || event?.modifierFlags.contains(.control) == true { openMenu() } else { toggle() }
    }
    @objc func toggle() {
        if turner.locked { turner.unlock() } else { turner.locked = true }
        store.set(turner.locked, forKey: "Locked")
        store.set(screen.way, forKey: "Way")
        show()
    }
    func openMenu() {
        let menu = NSMenu()
        func add(_ title: String, _ action: Selector, tag: Int = 0, on: Bool = false) {
            let entry = menu.addItem(withTitle: title, action: action, keyEquivalent: "")
            entry.target = self
            entry.tag = tag
            entry.state = on ? .on : .off
        }
        add("Lock Rotation", #selector(toggle), on: turner.locked)
        menu.addItem(.separator())
        add("Turn Left", #selector(byHand), tag: 270)
        add("Turn Right", #selector(byHand), tag: 90)
        item?.menu = menu
        item?.button?.performClick(nil)
        item?.menu = nil
    }
    @objc func byHand(_ sender: NSMenuItem) { quarter(sender.tag) }
    func quarter(_ by: Int) {
        guard let now = screen.way else { return }
        let way = (now + by) % 360
        screen.turn(to: way)
        store.set(way, forKey: "Way")
    }
}

if CommandLine.arguments.contains("--test") {
    var t = Turner(locked: false, last: nil)
    precondition(t.step(held: 270) == 270 && t.step(held: 270) == nil && t.step(held: -1) == nil && t.step(held: nil) == nil && t.step(held: 0) == 0)
    t.locked = true
    precondition(t.step(held: 90) == nil && t.step(held: 180) == nil)
    t.unlock()
    precondition(t.step(held: 180) == 180 && t.step(held: 180) == nil)
    precondition(NSImage(systemSymbolName: "lock.rotation", accessibilityDescription: nil) != nil && NSImage(systemSymbolName: "lock.rotation.open", accessibilityDescription: nil) != nil)
    testCharging()
    print("turn screen: ok")
    exit(0)
}
if CommandLine.arguments.contains("--look") { print("held", held() ?? -1, "screen", Screen().way ?? -1)
    print("charging:", Kernel.text("kern.tb321fu_charge").map { Charging($0)?.line ?? "not understood: \($0)" } ?? "no switches in this kernel")
    exit(0)
}
let app = NSApplication.shared, delegate = App()
app.delegate = delegate
app.setActivationPolicy(.accessory)
app.run()
