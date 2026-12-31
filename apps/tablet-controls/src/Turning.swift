// SPDX-License-Identifier: BSD-2-Clause-Patent
// Turning the picture. Turner, held() and Screen are Turn Screen's (../turn-screen/main.swift), word for word.
import AppKit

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

/// Turns the picture when the tablet is held another way. Locked, no clock runs at all.
final class Turning {
    let screen = Screen()
    private let store: UserDefaults
    private var turner: Turner, timer: Timer?
    /// False while the old Turn Screen still runs: two programs must not turn one picture.
    var allowed: () -> Bool = { true }

    init(store: UserDefaults) {
        self.store = store
        turner = Turner(locked: store.bool(forKey: "Locked"), last: nil)
    }
    var locked: Bool { turner.locked }
    var there: Bool { held() != nil }

    func start() {
        if turner.locked, allowed(), let kept = store.object(forKey: "Way") as? Int, ways.contains(kept) { screen.turn(to: kept) }
        clock()
    }
    private func clock() {
        timer?.invalidate()
        timer = nil
        guard !turner.locked, there else { return }
        let new = Timer(timeInterval: 0.4, repeats: true) { [weak self] _ in
            guard let self, let way = self.turner.step(held: held()), self.allowed() else { return }
            self.screen.turn(to: way)
        }
        new.tolerance = 0.1
        RunLoop.main.add(new, forMode: .common)
        timer = new
    }
    func lock(_ on: Bool) {
        guard on != turner.locked else { return }
        if on { turner.locked = true } else { turner.unlock() }
        store.set(on, forKey: "Locked")
        store.set(screen.way, forKey: "Way")
        clock()
    }
    /// By hand. It holds until the tablet is held another way, or for good when locked.
    func quarter(_ by: Int) {
        guard allowed(), let now = screen.way else { return }
        let way = (now + by) % 360
        screen.turn(to: way)
        store.set(way, forKey: "Way")
    }
}
