// SPDX-License-Identifier: BSD-2-Clause-Patent
// Run by ../stuck.sh. Fingers are made-up touch events given to the keyboard's own entrance for them; the bridge only notes which keys would be down.
import AppKit

@MainActor final class OPDTouchBridge {
    struct Touch { let down: Bool, x: Double, y: Double, moved: Double, fingers: Int }
    let mode: UInt32 = 1, hasExternalHardwareKeyboard = false, builtinDisplayID: UInt32 = 0
    var onTouch: ((Touch) -> Void)?, onExternalKeyboardChanged: ((Bool) -> Void)?
    var fingers = false, mods: UInt8 = 0, keys: [UInt8] = [], typed: [UInt8] = [], calls = 0
    @discardableResult func sendKeyStateMods(_ m: UInt8, keys p: UnsafePointer<UInt8>?, count: UInt32) -> Bool {
        let now: [UInt8] = p.map { p in (0..<Int(count)).map { p[$0] }.filter { $0 != 0 } } ?? []
        typed += now.filter { !keys.contains($0) }; mods = m; keys = now; calls += 1
        return true
    }
    @discardableResult func clearAllKeys() -> Bool { sendKeyStateMods(0, keys: nil, count: 0) }
    @discardableResult func sendConsumerTap(_ u: UInt16) -> Bool { true }
    @discardableResult func clearDirectTouchRect() -> Bool { true }
    @discardableResult func syncLogicalPanelFrame(_ f: NSRect, inScreenFrame s: NSRect, rotationDeg r: Int32) -> Bool { true }
    @discardableResult func syncSecondaryLogicalPanelFrame(_ f: NSRect, inScreenFrame s: NSRect, rotationDeg r: Int32) -> Bool { true }
    func glass(_ down: Bool) { fingers = down; onTouch?(Touch(down: down, x: 0.5, y: 0.9, moved: 0, fingers: 1)) }   // what the screen itself reports
}
func opdResolveBuiltinDisplayID() -> CGDirectDisplayID { CGMainDisplayID() }
@MainActor func opdBuiltinNSScreen(displayID: UInt32 = 0) -> NSScreen? { NSScreen.screens.first }
final class TestDefaults: @unchecked Sendable {
    var d: [String: Any] = ["KbdKeySoundEnabled": false, "KbdFloatingMode": 2, "KbdLandscapeStyle": 1]
    func object(forKey k: String) -> Any? { d[k] }
    func set(_ v: Any?, forKey k: String) { d[k] = v }
    func integer(forKey k: String) -> Int { d[k] as? Int ?? 0 }
    func bool(forKey k: String) -> Bool { d[k] as? Bool ?? false }
    func data(forKey k: String) -> Data? { d[k] as? Data }
    func string(forKey k: String) -> String? { d[k] as? String }
}
let testDefaults = TestDefaults()
nonisolated(unsafe) let testCenter = NotificationCenter()
extension NSWindow { func testFront() {} }
extension NotificationCenter { func postNotificationName(_ n: Notification.Name, object: String?, userInfo: [AnyHashable: Any]?, deliverImmediately: Bool) {} }

final class Finger: NSTouch {
    let name = NSUUID(); nonisolated(unsafe) var at = NSPoint.zero, now = NSTouch.Phase.began
    override var identity: any NSCopying & NSObjectProtocol { name }
    override var phase: NSTouch.Phase { now }
    override func location(in view: NSView?) -> NSPoint { at }
}
final class Touches: NSEvent {
    nonisolated(unsafe) var all: [Finger] = []
    override func touches(matching phase: NSTouch.Phase, in view: NSView?) -> Set<NSTouch> { Set(all.filter { phase.contains($0.now) }) }
}

@MainActor final class Case {
    let b = OPDTouchBridge(), k: OPDKeyboardController, f: OPDFocusMonitor, name: String
    var v: OPDMultiTouchKeyView { k.keyView }
    var down: [Finger] = [], wrong: [String] = []
    static var bad = 0, done = 0
    init(_ name: String) { self.name = name; k = OPDKeyboardController(bridge: b); f = OPDFocusMonitor(keyboard: k, bridge: b); k.focusMonitor = f; k.quickTypeEnabled = false; f.start(); k.show(animated: true); wait(0.1) }
    func wait(_ t: Double) { RunLoop.main.run(until: Date(timeIntervalSinceNow: t)) }
    func key(_ id: String) -> NSPoint { guard let c = v.cells.first(where: { $0.spec.id == id || $0.spec.id == id + "_l" }) else { fatalError("no key \(id) in \(v.cells.map { $0.spec.id })") }; return NSPoint(x: c.frame.midX, y: c.frame.midY) }
    func tell(_ x: Finger, _ p: NSTouch.Phase) {
        for o in down { o.now = .stationary }
        x.now = p; let e = Touches(); e.all = down; v.handleDirectTouchEvent(e, phase: p)
        if p == .ended || p == .cancelled { down.removeAll { $0 === x } }
    }
    func put(_ id: String) -> Finger { let x = Finger(); x.at = key(id); down.append(x); b.glass(true); tell(x, .began); return x }
    func move(_ x: Finger) { x.at.x += 3; tell(x, .moved) }
    func check(_ ok: Bool, _ what: String) { if !ok { wrong.append(what) } }
    func free(_ when: String) {     // nothing is held and nothing goes on by itself
        let n = b.typed.count; wait(0.25)
        check(b.mods == 0 && b.keys.isEmpty, "\(when): held system-wide: modifiers \(b.mods), keys \(b.keys)"); check(b.typed.count == n, "\(when): \(b.typed.count - n) keys typed in 0.25 s by nobody")
        check(!v.cursorTrackpadActive && v.contacts.isEmpty, "\(when): \(v.cursorTrackpadActive ? "cursor mode" : v.contacts.isEmpty ? "" : "a key held")"); check(v.activeCalloutKeyID == nil, "\(when): the letter's bubble stays"); check(!k.isTypingRecently, "\(when): counts as typing")
    }
    func types(_ when: String) { wait(0.3); let n = b.typed.count, x = put("q"); wait(0.03); b.glass(false); tell(x, .ended); wait(0.1); check(Array(b.typed[n...]) == [20], "\(when): q typed \(b.typed[n...])") }
    func end() { f.stop(); k.hide(animated: false); Case.done += 1; if !wrong.isEmpty { Case.bad += 1 }; print(wrong.isEmpty ? "right" : "WRONG", "|", name, wrong.isEmpty ? "" : "| " + wrong.joined(separator: "; ")); fflush(stdout) }
}

@MainActor func all() {
    var cases: [() -> Void] = []; func add(_ c: @escaping () -> Void) { cases.append(c) }
    let keys = ["space", "lshift", "cmd", "bs", "q"]
    for id in keys { add {
        let c = Case("\(id): hidden under the finger, its end never told"), x = c.put(id); c.wait(0.45)
        if id == "space" { c.check(c.v.cursorTrackpadActive, "no cursor mode to begin with") }
        c.k.hide(animated: true); c.wait(0.04); c.move(x); c.wait(0.7); c.free("hidden"); c.down = []
        c.k.show(animated: true); c.free("shown again"); c.b.glass(false); c.types("after it"); c.end()
    } }
    for id in keys { add {
        let c = Case("\(id): hidden and shown, the finger still there, lifted later"), x = c.put(id); c.wait(0.3)
        c.k.hide(animated: true); c.wait(0.04); c.move(x); c.wait(0.3); c.k.show(animated: true); c.move(x); c.wait(0.4); c.free("shown again")
        let n = c.b.typed.count; c.b.glass(false); c.tell(x, .ended); c.wait(0.1); c.check(c.b.typed.count == n, "its lifting types \(c.b.typed[n...])"); c.types("after it"); c.end()
    } }
    for id in keys { add { let c = Case("\(id): lifted unseen, the keyboard stays"); _ = c.put(id); c.wait(0.45); c.b.glass(false); c.wait(0.65); c.free("0.65 s later"); c.down = []; c.types("after it"); c.end() } }
    for (what, n, center) in [("another program in front", NSWorkspace.didActivateApplicationNotification, NSWorkspace.shared.notificationCenter), ("locked", Notification.Name("com.apple.screenIsLocked"), testCenter), ("asleep", NSWorkspace.willSleepNotification, NSWorkspace.shared.notificationCenter), ("screen off", NSWorkspace.screensDidSleepNotification, NSWorkspace.shared.notificationCenter)] {
        for id in keys { add { let c = Case("\(id): \(what), finger down"), x = c.put(id); c.wait(0.45); center.post(name: n, object: nil); c.move(x); c.wait(0.3); c.free("then"); c.b.glass(false); c.tell(x, .ended); c.types("after it"); c.end() } }
    }
    add {
        let c = Case("four fingers, one on the space bar, a second one selecting"), x = c.put("space"); c.wait(0.3); _ = c.put("q"); c.check(c.v.cursorSelectingText, "not selecting to begin with"); _ = c.put("e"); _ = c.put("t"); c.move(x)
        c.k.hide(animated: true); c.wait(0.05); for y in c.down { c.move(y) }; c.wait(0.6); c.free("hidden"); c.down = []; c.b.glass(false); c.k.show(animated: true); c.free("shown again"); c.types("after it"); c.end()
    }
    add {
        @MainActor func mouse(_ c: Case, _ t: NSEvent.EventType, _ id: String) -> NSEvent { NSEvent.mouseEvent(with: t, location: c.v.convert(c.key(id), to: nil), modifierFlags: [], timestamp: 0, windowNumber: 0, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)! }
        let c = Case("the pointer's button came up unseen"); c.v.mouseDown(with: mouse(c, .leftMouseDown, "space")); c.wait(0.3); c.check(c.v.cursorTrackpadActive, "no cursor mode to begin with")
        let n = c.b.typed.count; c.v.mouseDown(with: mouse(c, .leftMouseDown, "q")); c.wait(0.03); c.v.mouseUp(with: mouse(c, .leftMouseUp, "q")); c.wait(0.1); c.check(Array(c.b.typed[n...]) == [20], "the next click typed \(c.b.typed[n...])"); c.wait(0.3); c.free("then"); c.end()
    }
    add { let c = Case("two fingers pinch while Shift is held"); _ = c.put("lshift"); c.wait(0.1); c.check(c.b.mods != 0, "no Shift to begin with"); c.v.resetAllInputState(sendClear: false); c.down = []; c.free("then"); c.end() }
    // What has to stay as it was
    add { let c = Case("a finger that rests on the space bar for 3 s keeps the cursor mode"), x = c.put("space"); c.wait(3); c.check(c.v.cursorTrackpadActive, "ended"); let n = c.b.typed.count; for _ in 0..<8 { c.move(x); c.wait(0.02) }; c.check(c.b.typed.count > n, "moves no cursor"); c.b.glass(false); c.tell(x, .ended); c.free("lifted"); c.end() }
    add { let c = Case("Shift held for 2 s stays down, and is up when lifted"), x = c.put("lshift"); c.wait(2); c.check(c.b.mods == 2, "modifiers \(c.b.mods)"); c.b.glass(false); c.tell(x, .ended); c.wait(0.1); c.check(c.b.mods == 0 && c.b.keys.isEmpty, "held"); c.end() }
    add { let c = Case("Delete held repeats"), x = c.put("bs"); c.wait(1); c.check(c.b.typed.count > 5, "\(c.b.typed.count)"); c.b.glass(false); c.tell(x, .ended); c.free("lifted"); c.end() }
    add { let c = Case("20 letters, each told 0.2 s after the finger is up"); for _ in 0..<20 { let x = c.put("q"); c.wait(0.02); c.b.glass(false); c.wait(0.2); c.tell(x, .ended); c.wait(0.02) }; c.wait(0.1); c.check(c.b.typed == Array(repeating: 20, count: 20), "\(c.b.typed.count) typed"); c.end() }
    add { let c = Case("40 letters by two overlapping fingers"); var last: Finger?; for i in 0..<40 { let x = c.put(i % 2 == 0 ? "q" : "e"); c.wait(0.015); if let l = last { c.tell(l, .ended) }; last = x; c.wait(0.025) }; c.b.glass(false); c.tell(last!, .ended); c.wait(0.1); c.check(c.b.typed == (0..<40).map { $0 % 2 == 0 ? 20 : 8 }, "\(c.b.typed.count) typed"); c.end() }
    // Where it stands: nothing of a slide is left, and a hidden one is taken away
    let moves: [(String, [(Bool, Bool, Double)])] = [("shown", [(true, true, 0)]), ("hidden", [(false, true, 0)]), ("hidden twice, the second time while it fades", [(false, true, 0.05), (false, true, 0)]),
        ("hidden twice, the second time at once", [(false, true, 0.05), (false, false, 0)]), ("hidden and shown while it fades", [(false, true, 0.05), (true, true, 0)]), ("shown, hidden and shown while it slides", [(true, true, 0.06), (false, true, 0.06), (true, true, 0)])]
    for (what, steps) in moves { add {
        let c = Case("its place: \(what)"), l = c.k.containerView.layer!; c.wait(0.6)
        for (show, animated, then) in steps { if show { c.k.show(animated: animated) } else { c.k.hide(animated: animated) }; c.wait(then) }
        c.wait(0.8)
        c.check(CATransform3DIsIdentity(l.transform), "drawn \(l.transform.m42) points off"); c.check((l.animationKeys() ?? []).isEmpty, "still sliding")
        if steps.last!.0 { c.check(c.k.panel.frame == c.k.computeTargetFrame() && c.k.panel.alphaValue == 1, "at \(c.k.panel.frame), alpha \(c.k.panel.alphaValue)") }
        c.end()
    } }
    add { let c = Case("nothing to do while idle"); c.types("once"); c.wait(0.7); let n = c.b.calls; c.wait(1.6); c.check(c.b.calls == n && c.v.watchdogHeartbeatTimer == nil, "\(c.b.calls - n) reports"); c.end() }
    let part = Int(CommandLine.arguments[1])!, parts = Int(CommandLine.arguments[2])!
    for (i, c) in cases.enumerated() where i % parts == part { c() }     // they mostly wait, so several parts run side by side
    print("\(Case.done) cases, \(Case.bad) wrong"); exit(Case.bad == 0 ? 0 : 1)
}
NSApplication.shared.setActivationPolicy(.prohibited)
MainActor.assumeIsolated { all() }
