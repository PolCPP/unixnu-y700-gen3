// SPDX-License-Identifier: BSD-2-Clause-Patent
// Smaller pieces that the tests can reach: taking over Turn Screen's settings, the handle at the edge, the kept charge choice.
import AppKit

/// Turn Screen's choices, unless there are own ones already.
func takeOver(from old: (String) -> Any?, to store: UserDefaults) {
    for key in ["Locked", "Way", "ChargeLimit", "ChargePassthrough"] where store.object(forKey: key) == nil { if let value = old(key) { store.set(value, forKey: key) } }
}
/// Is the handle at the edge needed?
func handleWanted(_ mode: HandleMode, _ options: NSApplication.PresentationOptions, barHides: Bool, barInFullScreen: Bool) -> Bool {
    switch mode {
    case .always: return true
    case .never: return false
    case .automatic: return barHides || !options.isDisjoint(with: [.autoHideMenuBar, .hideMenuBar]) || (options.contains(.fullScreen) && !barInFullScreen)
    }
}

/// Where the handle goes, from below: where it is wanted, or just beside the keyboard's own handle when that is there.
func beside(_ wanted: CGFloat, _ height: CGFloat, _ taken: ClosedRange<CGFloat>?, _ room: ClosedRange<CGFloat>, gap: CGFloat = 12) -> CGFloat {
    let y = max(min(wanted, room.upperBound - height), room.lowerBound)
    guard let taken, y < taken.upperBound + gap, y + height > taken.lowerBound - gap else { return y }
    let free = [taken.upperBound + gap, taken.lowerBound - gap - height].filter { $0 >= room.lowerBound && $0 + height <= room.upperBound }
    return free.min { abs($0 - y) < abs($1 - y) } ?? y
}

/// Glass, unless the person asked for solid (hidden setting: defaults write local.tablet-controls Look solid) or macOS is asked for less of such things.
func glassWanted(_ look: String?, reduceTransparency: Bool, increaseContrast: Bool, reduceMotion: Bool) -> Bool {
    look != "solid" && !reduceTransparency && !increaseContrast && !reduceMotion
}

/// How the panel comes. Glass that fades in costs the tablet every second picture, so it is simply there, whole, in one picture. The setting Opening says otherwise.
enum Opening: String {
    case still, slide, fade
    var takes: Double { self == .still ? 0 : 0.15 }
    static func wanted(_ setting: String?, glass: Bool, reduceMotion: Bool) -> Opening { reduceMotion ? .still : setting.flatMap(Opening.init) ?? (glass ? .still : .fade) }
}
/// The handle: a small bar at the right edge, of glass or drawn. A tap or a pull inwards opens the panel, up and down moves it.
final class Handle: NSView {
    static let size = NSSize(width: 26, height: 112)
    var open: () -> Void = {}, moved: (CGFloat, Bool) -> Void = { _, _ in }
    private var from = NSPoint.zero, moving = false, done = false
    private let glass: Bool
    init(frame: NSRect, glass: Bool) {
        self.glass = glass
        super.init(frame: frame)
        guard glass else { return }
        let bar = NSGlassEffectView(frame: NSRect(x: frame.width - 12, y: frame.height / 2 - 36, width: 8, height: 72)), middle = NSView()
        bar.cornerRadius = 4
        bar.contentView = middle
        addSubview(bar)
    }
    required init?(coder _: NSCoder) { nil }
    override func hitTest(_ point: NSPoint) -> NSView? { super.hitTest(point) == nil ? nil : self }
    override func acceptsFirstMouse(for _: NSEvent?) -> Bool { true }
    override func draw(_: NSRect) {
        if !glass {
            let bar = NSBezierPath(roundedRect: NSRect(x: bounds.maxX - 9, y: bounds.midY - 34, width: 5, height: 68), xRadius: 2.5, yRadius: 2.5)
            NSColor.white.withAlphaComponent(0.75).setFill(); bar.fill()
            NSColor.black.withAlphaComponent(0.45).setStroke(); bar.lineWidth = 1; bar.stroke()
            NSColor.black.withAlphaComponent(0.01).setFill(); bounds.fill(using: .sourceOver)  // so that a tap beside the bar counts too; with glass see Quiet.keepTaps
        }
    }
    override func mouseDown(with _: NSEvent) { from = NSEvent.mouseLocation; moving = false; done = false }
    override func mouseDragged(with _: NSEvent) {
        let now = NSEvent.mouseLocation
        if done { return }
        if !moving, from.x - now.x > 24 { done = true; later(); return }
        if !moving, abs(now.y - from.y) > 12 { moving = true }
        if moving { moved(now.y - from.y, false); from = now }
    }
    override func mouseUp(with _: NSEvent) { if moving { moved(0, true) } else if !done { later() } }
    private func later() { let open = open; DispatchQueue.main.async { open() } }      // opening takes this window away, so not from its own event
}

/// The keyboard watches every tap outside its own frame, so taps on the panel can make it go (nothing to type in has the focus) or come (something has). It shall be
/// afterwards as it was before: what it said first, or what the person asked for in the panel.
struct KeyboardKeep: Equatable {
    var shown: Bool?                            // nil: not known, or switched off; then it is left alone
    mutating func heard(_ now: Bool) { if shown == nil { shown = now } }
    /// The word that puts it back, or nil.
    func word(_ now: Bool) -> String? { shown == nil || shown == now ? nil : shown! ? "show" : "hide" }
}

/// The kept choices for charging and the cover. The kernel forgets them at a restart; they are written again as soon as their drivers are there, and then no clock runs.
final class Keeper {
    static let limit = "kern.tb321fu_charge_limit", way = "kern.tb321fu_charge_bypass", cover = "kern.tb321fu_cover"
    static let coverOn = 3                      // sleeps and wakes; 1 and 2 only watch
    private let store: UserDefaults, write: (String, Int) -> Int32
    private(set) var owed: [(name: String, value: Int)] = []
    private var timer: Timer?, tries = 0
    init(store: UserDefaults, write: @escaping (String, Int) -> Int32 = Kernel.write) { self.store = store; self.write = write }
    /// charge: false while the old Turn Screen still runs, which has the charging.
    func start(charge: Bool = true) {
        if charge, let limit = store.object(forKey: "ChargeLimit") as? Int { owed.append((Self.limit, limit)) }
        if charge, let way = store.object(forKey: "ChargePassthrough") as? Bool { owed.append((Self.way, way ? 1 : 0)) }
        if let cover = store.object(forKey: "Cover") as? Bool { owed.append((Self.cover, cover ? Self.coverOn : 0)) }
        pay()
        guard !owed.isEmpty else { return }
        let new = Timer(timeInterval: 10, repeats: true) { [weak self] _ in self?.pay() }
        new.tolerance = 2
        RunLoop.main.add(new, forMode: .common)
        timer = new
    }
    func pay() {
        tries += 1
        owed.removeAll { let error = write($0.name, $0.value); return error == 0 || error == EINVAL }
        if owed.isEmpty || tries > 60 { timer?.invalidate(); timer = nil }      // ten minutes: this kernel has no such switch
    }
    /// The new choice counts, not the kept one. "" or what went wrong; then the old choice stays.
    func set(_ name: String, _ value: Int) -> String {
        owed.removeAll { $0.name == name }
        let error = write(name, value)
        guard error == 0 else { return String(cString: strerror(error)) }
        switch name {
        case Self.limit: store.set(value, forKey: "ChargeLimit")
        case Self.way: store.set(value == 1, forKey: "ChargePassthrough")
        default: store.set(value == Self.coverOn, forKey: "Cover")
        }
        return ""
    }
    /// A moment after it was switched on: the driver takes the switch back when its sensor does not answer. Then that is the choice too. "" or what to say.
    func coverHeld(_ now: Int?) -> String {
        if now == Self.coverOn || store.object(forKey: "Cover") as? Bool != true { return "" }
        store.set(false, forKey: "Cover")
        return "The cover's sensor does not answer, so it stays off."
    }
}
