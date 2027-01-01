// SPDX-License-Identifier: BSD-2-Clause-Patent
// When the keyboard comes and goes. Takes the place of the OPPO Pad Mini project's OPDFocusMonitor.swift and keeps its names where the keyboard
// uses them; the kinds of field, the password watcher and the text before the cursor are that project's.
//
// It comes when a tap (not a scroll) ends in a place where text can be typed, or when that tap itself opened such a place. It goes when macOS
// says that the typing place is gone. It does not come because a program came to the front, and no answer is never taken for "no text here".
import AppKit
@preconcurrency import ApplicationServices
import Carbon
import QuartzCore

enum OPDInputContextKind: Int, Equatable, Sendable {
    case normal = 0, url, email, search, password, terminal, messaging
    var returnKeyLabel: String {
        switch self {
        case .url: return "Go"
        case .search: return "Search"
        case .messaging: return "Send"
        case .password, .email: return "Done"
        case .terminal, .normal: return "Return"
        }
    }
    var returnKeySymbol: String {
        switch self {
        case .url: return "arrow.right"
        case .search: return "magnifyingglass"
        case .messaging: return "paperplane.fill"
        case .password, .email: return "checkmark"
        case .terminal, .normal: return "return"
        }
    }
}

struct OPDFocusPerfContext {
    let trigger: String
    let pid: pid_t
    let role: String
    let tTapDown: CFTimeInterval
    let tEventStart: CFTimeInterval
    let tAxFetchMs: Double
    let tEditableMs: Double
    var focusedFrameInScreen: NSRect = .zero
    var inputContextKind: OPDInputContextKind = .normal
}

// What macOS says about the place that has the keyboard's attention.
struct FocusField: @unchecked Sendable {
    let element: AXUIElement, key: UInt, pid: pid_t, role: String, frame: CGRect, kind: OPDInputContextKind   // frame from the top left
}
enum FocusAnswer: @unchecked Sendable {
    case text(FocusField)       // text can be typed
    case other(String, Bool)    // it cannot; what it is, and whether the program tells anything at all
    case unknown                // no answer in time
}

// The questions to other programs. Every one may take its time, so never from the main thread.
enum FocusLook {
    static let patience: Float = 0.35
    static let textRoles: Set<String> = ["AXTextField", "AXSecureTextField", "AXTextArea", "AXSearchField", "AXComboBox", "AXTextView"]
    // Programs whose text area does not let others write into it, though one types there.
    static let terminals: Set<String> = [
        "com.apple.terminal", "com.googlecode.iterm2", "com.mitchellh.ghostty", "org.alacritty", "net.kovidgoyal.kitty", "com.github.wez.wezterm",
        "dev.warp.warp-stable"]
    static let editors: Set<String> = ["com.microsoft.vscode", "com.todesktop.230313mzl4w4u92", "com.apple.dt.xcode", "dev.zed.zed", "com.sublimetext.4"]
    static let messengers: Set<String> = [
        "com.apple.mobilesms", "com.tencent.xinwechat", "com.tinyspeck.slackmacgap", "com.hnc.discord", "ru.keepcoder.telegram", "com.apple.mail",
        "net.whatsapp.whatsapp"]

    static func value(_ e: AXUIElement, _ name: String) -> (AXError, CFTypeRef?) {
        var r: CFTypeRef?
        let error = AXUIElementCopyAttributeValue(e, name as CFString, &r)
        return (error, r)
    }
    static func text(_ e: AXUIElement, _ name: String) -> String? { value(e, name).1 as? String }
    static func element(_ e: AXUIElement, _ name: String) -> AXUIElement? {
        guard let r = value(e, name).1, CFGetTypeID(r) == AXUIElementGetTypeID() else { return nil }
        return (r as! AXUIElement)
    }
    static func settable(_ e: AXUIElement, _ name: String) -> Bool? {
        var b = DarwinBoolean(false)
        return AXUIElementIsAttributeSettable(e, name as CFString, &b) == .success ? b.boolValue : nil
    }

    // Browsers keep the fields of a page to themselves until somebody asks what the program is; those made with Electron want to be told.
    static func wake(_ pid: pid_t) {
        let app = AXUIElementCreateApplication(pid)
        AXUIElementSetMessagingTimeout(app, patience)
        _ = value(app, kAXRoleAttribute)
        AXUIElementSetAttributeValue(app, "AXManualAccessibility" as CFString, kCFBooleanTrue)
    }

    static func focused(front: pid_t, me: pid_t, everywhere: Bool = true) -> FocusAnswer {
        let all = AXUIElementCreateSystemWide()
        AXUIElementSetMessagingTimeout(all, patience)
        let app = AXUIElementCreateApplication(front)
        AXUIElementSetMessagingTimeout(app, patience)
        if front != 0 { _ = value(app, kAXRoleAttribute) }     // again each time: a browser forgets it after a while
        var (error, found): (AXError, CFTypeRef?) = everywhere ? value(all, kAXFocusedUIElementAttribute) : (.cannotComplete, nil)
        if found == nil, front != 0, front != me { (error, found) = value(app, kAXFocusedUIElementAttribute) }
        guard let found, CFGetTypeID(found) == AXUIElementGetTypeID() else {
            return error == .noValue || error == .attributeUnsupported ? .other("nothing", false) : .unknown
        }
        return judge(found as! AXUIElement, me: me)
    }

    static func judge(_ e: AXUIElement, me: pid_t) -> FocusAnswer {
        var pid: pid_t = 0
        AXUIElementGetPid(e, &pid)
        guard pid != me else { return .unknown }
        AXUIElementSetMessagingTimeout(e, patience)
        let (error, r) = value(e, kAXRoleAttribute)
        guard let role = r as? String else { return error == .cannotComplete || error == .invalidUIElement ? .unknown : .other("no role", false) }
        let sub = text(e, kAXSubroleAttribute) ?? ""
        let bundle = NSRunningApplication(processIdentifier: pid)?.bundleIdentifier?.lowercased() ?? ""
        guard textRoles.contains(role) || sub == "AXSearchField" || sub == "AXSecureTextField" else {
            // A piece of a text on a page that can be written in as a whole.
            if let whole = element(e, "AXHighestEditableAncestor") ?? element(e, "AXEditableAncestor"), !CFEqual(whole, e),
               let inside = text(whole, kAXRoleAttribute), textRoles.contains(inside) { return judge(whole, me: me) }
            return .other(role, !["AXApplication", "AXWindow", "AXUnknown", ""].contains(role))
        }
        if let on = value(e, kAXEnabledAttribute).1 as? NSNumber, !on.boolValue { return .other(role + ", off", true) }
        if settable(e, kAXValueAttribute) == false && !terminals.contains(bundle) { return .other(role + ", read only", true) }

        var place = CGRect.zero
        if let p = value(e, kAXPositionAttribute).1, let s = value(e, kAXSizeAttribute).1, CFGetTypeID(p) == AXValueGetTypeID(), CFGetTypeID(s) == AXValueGetTypeID() {
            AXValueGetValue(p as! AXValue, .cgPoint, &place.origin)
            AXValueGetValue(s as! AXValue, .cgSize, &place.size)
        }
        return .text(FocusField(element: e, key: (UInt(bitPattern: Int(CFHash(e))) &* 31) ^ UInt(bitPattern: Int(pid)), pid: pid, role: role, frame: place,
                                kind: kind(e, role: role, sub: sub, bundle: bundle)))
    }

    static func kind(_ e: AXUIElement, role: String, sub: String, bundle: String) -> OPDInputContextKind {
        if role == "AXSecureTextField" || sub == "AXSecureTextField" { return .password }
        if role == "AXSearchField" || sub == "AXSearchField" { return .search }
        if terminals.contains(bundle) || editors.contains(bundle) { return .terminal }
        let about = [kAXDescriptionAttribute, kAXPlaceholderValueAttribute, kAXTitleAttribute].compactMap { text(e, $0) }.joined(separator: " ").lowercased()
        func says(_ words: String...) -> Bool { words.contains { about.contains($0) } }
        if says("url", "address", "http", "website", "dirección") && !says("mail") { return .url }
        if says("email", "e-mail", "correo") { return .email }
        if says("search", "buscar") { return .search }
        if role == "AXTextArea" && says("terminal", "shell", "editor") { return .terminal }
        if messengers.contains(bundle) || says("message", "mensaje") { return .messaging }
        return .normal
    }
}

// The rules by themselves, so that they can be tested without a screen (test.swift).
struct FocusRules {
    enum Why { case tap, twice, moved }          // looked after a tap, after the second of two quick ones, because macOS said that the attention moved
    static let longestTap = 0.9, farthest: CGFloat = 14, near: CGFloat = 12, opened = 0.8
    static func isTap(seconds: Double, moved: CGFloat, fingers: Int) -> Bool { fingers <= 1 && seconds <= longestTap && moved <= farthest }
    // inside: the tap was in this field; new: it was not the typing place before the tap; same: in the same program, or in a panel over it
    static func show(_ why: Why, inside: Bool, new: Bool, same: Bool, sinceTap: Double) -> Bool {
        switch why {
        case .tap, .twice: return inside || (new && same && sinceTap <= opened)
        case .moved: return new && sinceTap <= opened && (inside || same)
        }
    }
}

@MainActor
final class OPDFocusMonitor {
    private weak var keyboard: OPDKeyboardController?
    private weak var bridge: OPDTouchBridge?
    private let queue = DispatchQueue(label: "local.touch-keyboard.focus", qos: .userInteractive)
    private let me = ProcessInfo.processInfo.processIdentifier
    var onFocusedElementChanged: ((OPDInputContextKind) -> Void)?
    var debugLogging = false
    private(set) var lastFocusedFrameInScreen: NSRect = .zero
    private(set) var lastInputContextKind: OPDInputContextKind = .normal
    var isTrusted: Bool { AXIsProcessTrusted() }

    private var started = false
    private var field: FocusField?               // where text can be typed now
    private var ours = false                     // the keyboard is up for a field, so it goes with it; one that the user called stays
    private var showing = false
    private var watched: pid_t = 0, observer: AXObserver?
    private var works: [DispatchWorkItem] = [], hideWork: DispatchWorkItem?
    private var watchers: [NSObjectProtocol] = [], monitors: [Any] = [], secureTimer: Timer?, lockWatcher: NSObjectProtocol?, liftWork: DispatchWorkItem?

    // The tap being made or the last one
    private var downAt = NSPoint.zero, downTime = -10.0, upTime = -10.0, lastTouch = -10.0, before: UInt = 0, beforePID: pid_t = 0
    private var previousTap = -10.0, previousAt = NSPoint.zero, tapped = false, onKeys = false

    init(keyboard: OPDKeyboardController, bridge: OPDTouchBridge) { self.keyboard = keyboard; self.bridge = bridge }

    private var now: Double { CACurrentMediaTime() }
    private var front: pid_t { NSWorkspace.shared.frontmostApplication?.processIdentifier ?? 0 }
    private var wanted: Bool { keyboard?.autoPopupEnabled == true }
    private var quiet: Bool { keyboard?.silenceOnExternalKeyboard == true && bridge?.hasExternalHardwareKeyboard == true }
    private func log(_ s: String) { opdKbdPerfLog("[focus] " + s) }

    func start() {
        guard !started else { return }
        started = true
        let center = NSWorkspace.shared.notificationCenter
        watchers.append(center.addObserver(forName: NSWorkspace.didActivateApplicationNotification, object: nil, queue: .main) { [weak self] n in
            let pid = (n.userInfo?[NSWorkspace.applicationUserInfoKey] as? NSRunningApplication)?.processIdentifier ?? 0
            MainActor.assumeIsolated { self?.keyboard?.letGo(); self?.cameToFront(pid) }
        })
        watchers.append(center.addObserver(forName: NSWorkspace.didDeactivateApplicationNotification, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.checkSecure() }
        })
        // Locked, asleep or another user's: no finger's end is told then.
        for n in [NSWorkspace.willSleepNotification, NSWorkspace.screensDidSleepNotification, NSWorkspace.sessionDidResignActiveNotification] {
            watchers.append(center.addObserver(forName: n, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.keyboard?.letGo() } })
        }
        lockWatcher = DistributedNotificationCenter.default().addObserver(forName: .init("com.apple.screenIsLocked"), object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.keyboard?.letGo() } }
        // macOS tells other programs nothing of touches, the screen itself does (Bridge.swift). The pointer of a mouse or a touchpad as usual.
        bridge?.onTouch = { [weak self] t in self?.touch(t) }
        for m in [NSEvent.addGlobalMonitorForEvents(matching: [.leftMouseDown], handler: { [weak self] _ in
                      let p = NSEvent.mouseLocation; MainActor.assumeIsolated { self?.pointer(down: true, p) } }),
                  NSEvent.addGlobalMonitorForEvents(matching: [.leftMouseUp], handler: { [weak self] _ in
                      let p = NSEvent.mouseLocation; MainActor.assumeIsolated { self?.pointer(down: false, p) } })] { if let m { monitors.append(m) } }
        keyboard?.onVisibilityChanged = { [weak self] up in
            guard let self else { return }
            if !up { self.ours = false; self.openedForPassword = false } else if !self.showing { self.ours = false; self.look(.moved, may: false) }
        }
        secureActive = IsSecureEventInputEnabled()
        let t = Timer(timeInterval: 0.5, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.checkSecure() } }
        t.tolerance = 0.25
        RunLoop.main.add(t, forMode: .common)
        secureTimer = t
        cameToFront(front)
        log("started trusted=\(isTrusted ? 1 : 0)")
    }
    func stop() {
        guard started else { return }
        started = false
        secureTimer?.invalidate(); secureTimer = nil
        forget(); unwatch()
        for w in watchers { NSWorkspace.shared.notificationCenter.removeObserver(w) }
        for m in monitors { NSEvent.removeMonitor(m) }
        if let w = lockWatcher { DistributedNotificationCenter.default().removeObserver(w) }
        watchers = []; monitors = []; lockWatcher = nil; liftWork?.cancel()
        bridge?.onTouch = nil
    }
    func noteManualDismiss() { forget() }        // the next tap brings it back
    func refreshSettingAndTrust() { if started { unwatch(); cameToFront(front) } }
    private func forget() {
        works.forEach { $0.cancel() }; works = []
        hideWork?.cancel(); hideWork = nil
    }

    // MARK: taps
    private func touch(_ t: OPDTouchBridge.Touch) {
        // The last finger is up. Half a second later the keys have heard of it too, or they never will.
        liftWork?.cancel(); liftWork = nil
        if !t.down, keyboard?.isVisible == true {
            let w = DispatchWorkItem { [weak self] in if self?.bridge?.fingers == false { self?.keyboard?.noFingers() } }
            liftWork = w
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5, execute: w)
        }
        guard let s = opdBuiltinNSScreen()?.frame else { return }
        lastTouch = now
        let p = NSPoint(x: s.minX + t.x * s.width, y: s.maxY - t.y * s.height)
        if t.down { began(p) } else { ended(p, far: t.moved, fingers: t.fingers) }
    }
    private func pointer(down: Bool, _ p: NSPoint) {
        guard now - lastTouch > 1 else { return }    // macOS's own click for the touch
        if down { began(p) } else { ended(p, far: hypot(p.x - downAt.x, p.y - downAt.y), fingers: 1) }
    }
    func began(_ p: NSPoint) {
        guard let k = keyboard else { return }
        downAt = p; downTime = now; tapped = false
        onKeys = k.containsScreenPoint(p) || NSApp.windows.contains { $0.isVisible && !$0.ignoresMouseEvents && $0.frame != k.currentPanelFrame && $0.frame.contains(p) }
        guard !onKeys else { return }
        before = field?.key ?? 0; beforePID = front
        if k.isVisible && k.isComposing { k.clearCompositionOnExternalTap() }
    }
    func ended(_ p: NSPoint, far: CGFloat, fingers: Int) {
        guard let k = keyboard, !onKeys else { return }
        upTime = now
        tapped = FocusRules.isTap(seconds: upTime - downTime, moved: far, fingers: fingers)
        let twice = tapped && upTime - previousTap < 0.6 && hypot(p.x - previousAt.x, p.y - previousAt.y) < 40
        previousTap = tapped ? upTime : -10; previousAt = p
        if debugLogging || keyboardLog { log(String(format: "%@ at %.0f,%.0f far %.0f fingers %d %.2f s", tapped ? (twice ? "second tap" : "tap") : "no tap", p.x, p.y, far, fingers, upTime - downTime)) }
        guard isTrusted, twice && k.doubleTapToShowEnabled || wanted else { return }
        works.forEach { $0.cancel() }; works = []
        // The attention moves a little after the finger is up, later in a slow program: ask until there is a field.
        for (n, wait) in (tapped ? [0.03, 0.15, 0.35, 0.7] : [0.25]).enumerated() {
            let w = DispatchWorkItem { [weak self] in self?.look(twice ? .twice : .tap, may: self?.tapped == true, hides: n > 0 || self?.tapped == false) }
            works.append(w)
            DispatchQueue.main.asyncAfter(deadline: .now() + wait, execute: w)
        }
    }

    // MARK: asking
    private func look(_ why: FocusRules.Why, may: Bool, hides: Bool = true) {
        guard isTrusted else { return }
        let f = front, m = me, t = now
        guard f != m else { return }
        queue.async { [weak self] in
            let a = FocusLook.focused(front: f, me: m)
            Task { @MainActor [weak self] in self?.take(a, why, may: may, hides: hides, asked: t) }
        }
    }
    private func take(_ a: FocusAnswer, _ why: FocusRules.Why, may: Bool, hides: Bool, asked: Double) {
        guard let k = keyboard, started, !locked else { return }
        switch a {
        case .unknown:
            log("no answer")
        case .other(let what, let tells):
            if field != nil { log("no text here: \(what)") }
            // A program that says nothing about itself: two quick taps are the way to call the keyboard there.
            if why == .twice && !tells && may && !k.isVisible && k.doubleTapToShowEnabled && !quiet { works.forEach { $0.cancel() }; works = []; show("two taps", nil, asked); return }
            // macOS's own password windows tell nothing, so there the protection of typed text counts; elsewhere a program may keep it on for long.
            guard hides, !k.isTypingRecently, tells || !IsSecureEventInputEnabled() else { return }
            if field != nil { field = nil; lastFocusedFrameInScreen = .zero; lastInputContextKind = .normal; onFocusedElementChanged?(.normal) }
            hideSoon()
        case .text(let f):
            hideWork?.cancel(); hideWork = nil
            let changed = f.key != field?.key
            field = f; lastInputContextKind = f.kind
            let top = NSScreen.screens.first?.frame.maxY ?? 0
            lastFocusedFrameInScreen = f.frame.isEmpty ? .zero : opdQuartzToAppKitRect(f.frame, primaryScreenMaxY: top)
            if changed { onFocusedElementChanged?(f.kind) }
            if k.isVisible { ours = true; return }
            guard may, !quiet, why == .twice ? k.doubleTapToShowEnabled || wanted : wanted else { return }
            let r = lastFocusedFrameInScreen
            let inside = r.isEmpty || r.insetBy(dx: -FocusRules.near, dy: -FocusRules.near).contains(downAt)
            guard FocusRules.show(why, inside: inside, new: f.key != before, same: f.pid == beforePID || f.pid != front, sinceTap: now - upTime) else {
                log("a field, but not tapped: \(f.role)"); return
            }
            works.forEach { $0.cancel() }; works = []
            ours = true
            show(why == .moved ? "opened by the tap" : why == .twice ? "two taps" : "tap", f, asked)
        }
    }
    private func show(_ why: String, _ f: FocusField?, _ asked: Double) {
        guard let k = keyboard, !k.isVisible else { return }
        showing = true
        k.show(animated: true, perfContext: OPDFocusPerfContext(trigger: why, pid: f?.pid ?? 0, role: f?.role ?? "-", tTapDown: downTime, tEventStart: asked,
            tAxFetchMs: 0, tEditableMs: 0, focusedFrameInScreen: lastFocusedFrameInScreen, inputContextKind: f?.kind ?? .normal))
        showing = false
    }
    private func hideSoon() {
        guard let k = keyboard, k.isVisible, ours, hideWork == nil else { return }
        let w = DispatchWorkItem { [weak self] in
            guard let self, let k = self.keyboard else { return }
            self.hideWork = nil
            guard self.ours, self.field == nil, self.wanted, !k.isTypingRecently else { return }
            self.log("goes"); k.hide(animated: true, manual: false)
        }
        hideWork = w
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.2, execute: w)      // between two fields there is a moment without one
    }

    // MARK: programs
    private func cameToFront(_ pid: pid_t) {
        checkSecure()
        guard pid != 0, pid != me, isTrusted, wanted else { if pid != me { unwatch() }; return }
        if pid != watched { watch(pid) }
        look(.moved, may: false)
    }
    private func watch(_ pid: pid_t) {
        unwatch()
        watched = pid
        let me = Unmanaged.passUnretained(self).toOpaque()
        nonisolated(unsafe) let context = me
        queue.async { [weak self] in
            FocusLook.wake(pid)
            var o: AXObserver?
            guard AXObserverCreate(pid, { _, _, _, context in
                guard let context else { return }
                let m = Unmanaged<OPDFocusMonitor>.fromOpaque(context).takeUnretainedValue()
                MainActor.assumeIsolated { m.attentionMoved() }
            }, &o) == .success, let o else { return }
            let app = AXUIElementCreateApplication(pid)
            AXUIElementSetMessagingTimeout(app, FocusLook.patience)
            for n in [kAXFocusedUIElementChangedNotification, kAXFocusedWindowChangedNotification] { AXObserverAddNotification(o, app, n as CFString, context) }
            nonisolated(unsafe) let made = o
            Task { @MainActor [weak self] in
                guard let self, self.watched == pid, self.started else { return }
                CFRunLoopAddSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(made), .commonModes)
                self.observer = made
            }
        }
    }
    private func unwatch() {
        if let o = observer { CFRunLoopRemoveSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(o), .commonModes) }
        observer = nil; watched = 0
    }
    private func attentionMoved() { look(.moved, may: tapped && now - upTime <= FocusRules.opened) }

    // MARK: passwords
    // macOS's own password windows do not say that they are there, but they switch on the protection of typed text.
    private var secureActive = false, openedForPassword = false
    private var locked: Bool {
        if case .valid(_, let l) = OPDSessionLockSnapshot.fromCGSessionDictionary(CGSessionCopyCurrentDictionary() as? [String: Any]) { return l }
        return false
    }
    private func checkSecure() {
        let on = IsSecureEventInputEnabled()
        guard on != secureActive else { return }
        secureActive = on
        guard let k = keyboard, !locked else { return }
        if on {
            onFocusedElementChanged?(.password)
            guard wanted, !quiet, !k.isVisible else { return }
            lastInputContextKind = .password
            show("password", nil, now)
            openedForPassword = true
        } else if k.isVisible {
            if openedForPassword { openedForPassword = false; ours = true }
            look(.moved, may: false)
        }
    }

    /// Up to 64 characters before the cursor, for the word suggestions.
    func readTextBeforeCursorAsync(completion: @escaping @MainActor (String) -> Void) {
        guard isTrusted, let f = field, f.kind != .password else { completion(""); return }
        queue.async {
            var found = ""
            if let all = FocusLook.text(f.element, kAXValueAttribute) as NSString?, all.length > 0 {
                var end = all.length, range = CFRange(location: 0, length: 0)
                if let r = FocusLook.value(f.element, kAXSelectedTextRangeAttribute).1, CFGetTypeID(r) == AXValueGetTypeID(),
                   AXValueGetValue(r as! AXValue, .cfRange, &range), range.location >= 0 { end = min(end, range.location) }
                let from = max(0, end - 64)
                found = all.substring(with: NSRange(location: from, length: end - from))
            }
            let text = found
            Task { @MainActor in completion(text) }
        }
    }
}
