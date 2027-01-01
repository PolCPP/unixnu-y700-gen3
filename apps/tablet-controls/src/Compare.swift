// SPDX-License-Identifier: BSD-2-Clause-Patent
// Glass against solid on the tablet itself, from the display driver's record of its last 128 pictures (sysctl debug.tb321fu_frames, readable by everybody):
// when a picture arrived at the driver, when it was handed to the panel (in between lies the wait for the graphics), when it was seen. Times in microseconds.
import SwiftUI

/// From one reading of a clock or a counter to a later one. Below nothing when it went back or round: on the tablet the system's count of a program's work did go back, by 6 ms.
func span(_ from: UInt64, _ to: UInt64) -> Double { Double(Int64(bitPattern: to &- from)) }

struct Picture: Equatable { var arrived: UInt64, flipped: UInt64, seen: UInt64 }
/// What happened to the pictures of one step.
struct Judged: Equatable {
    var pictures = 0, late = 0, first: Double?, longest = 0.0, wait = 0.0        // first: from the step to its first picture on the panel; wait: mean from arrival to hand-over; ms
    /// Late: more than one refresh of 120 Hz after the one before, as in the tool frames: over 12.5 ms; a pause of 100 ms and more is rest, not motion.
    init(_ all: [Picture], from: UInt64, to: UInt64) {
        let own = all.filter { $0.arrived >= from && $0.arrived < to && $0.flipped >= $0.arrived }.sorted { $0.arrived < $1.arrived }
        pictures = own.count
        guard let one = own.first else { return }
        func at(_ p: Picture) -> UInt64 { p.seen >= p.flipped ? p.seen : p.flipped }
        first = span(from, at(one)) / 1000
        wait = own.reduce(0) { $0 + span($1.arrived, $1.flipped) } / Double(own.count) / 1000
        for (a, b) in zip(own, own.dropFirst()) {
            let gap = span(at(a), at(b)) / 1000
            if gap <= 0 || gap >= 100 { continue }
            if gap > 12.5 { late += 1 }
            longest = max(longest, gap)
        }
    }
}
/// The record as the kernel gives it: 16 words, the second is how many pictures there were; then 128 times five numbers.
func pictures(_ raw: [UInt8]) -> (count: UInt32, ring: [Picture])? {
    guard raw.count == 64 + 128 * 40 else { return nil }
    return raw.withUnsafeBytes { bytes in
        guard bytes.load(as: UInt32.self) == 1 else { return nil }
        return (bytes.load(fromByteOffset: 4, as: UInt32.self), (0..<128).map { i in
            func n(_ k: Int) -> UInt64 { bytes.load(fromByteOffset: 64 + i * 40 + k * 8, as: UInt64.self) }
            return Picture(arrived: n(0), flipped: n(1), seen: n(2))
        })
    }
}
/// The pictures of the whole run, put together from one look at the record after the other. The driver's count may start again or go round.
struct Collected {
    var all: [Picture] = [], lost = 0
    private var next: UInt32?
    mutating func take(_ now: (count: UInt32, ring: [Picture])) {
        guard now.ring.count == 128 else { return }
        let end = now.count &- 2                                        // the last ones may not be on the panel yet
        var from = next ?? end
        let new = Int(Int32(bitPattern: end &- from))
        if new > 120 { lost += new - 120; from = end &- 120 }
        if new > 0 { while from != end { all.append(now.ring[Int(from & 127)]); from &+= 1 } }
        next = end
    }
}
/// Looks at the record again and again; the kernel keeps only the last second.
final class Recorder {
    private let queue = DispatchQueue(label: "record", qos: .userInitiated), timer: DispatchSourceTimer, read: () -> (count: UInt32, ring: [Picture])?
    private var seen = Collected()
    static func read() -> (count: UInt32, ring: [Picture])? {
        var raw = [UInt8](repeating: 0, count: 64 + 128 * 40), size = raw.count
        return sysctlbyname("debug.tb321fu_frames", &raw, &size, nil, 0) == 0 && size == raw.count ? pictures(raw) : nil
    }
    init?(_ read: @escaping () -> (count: UInt32, ring: [Picture])? = Recorder.read) {
        guard read() != nil else { return nil }
        self.read = read
        timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now(), repeating: 0.2)
        timer.setEventHandler { [weak self] in self?.look() }
        timer.resume()
    }
    private func look() {
        if let now = read() { seen.take(now) }
    }
    func stop() -> (all: [Picture], lost: Int) { queue.sync { look(); timer.cancel(); return (seen.all, seen.lost) } }
}

/// This program's memory in MB, as Activity Monitor counts it.
func footprint() -> Double {
    var info = task_vm_info_data_t(), count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / 4)
    _ = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) { task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count) } }
    return Double(info.phys_footprint) / 1_048_576
}

/// What this program did so far: ms on a processor, and how often it was woken up.
struct Work {
    var ms: Double, woken: UInt64
    static func now() -> Work {
        var info = rusage_info_v4()
        _ = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: rusage_info_t?.self, capacity: 1) { proc_pid_rusage(getpid(), RUSAGE_INFO_V4, $0) } }
        return Work(ms: Double(clock()) / 1000, woken: info.ri_interrupt_wkups &+ info.ri_pkg_idle_wkups)
    }
    /// ms since then; nil when the count went back.
    func since(_ old: Work) -> Double? { ms >= old.ms ? ms - old.ms : nil }
    func words(since old: Work, seconds: Double) -> String {
        "at rest, not on the screen: " + (since(old).map { String(format: "%.2f ms of work", $0) } ?? String(format: "work unknown, the system's count went back by %.2f ms", old.ms - ms))
            + String(format: " and %.0f wake-ups in %.1f s", max(span(old.woken, woken), 0), seconds)
    }
}

@MainActor final class Compare {
    struct Step { var look: String, what: String, from: UInt64, to: UInt64, own: Double, all: Double? }       // all: nil when the count went back
    private let level: NSWindow.Level, place: NSRect
    private var steps: [Step] = []
    init(level: NSWindow.Level, place: NSRect) { self.level = level; self.place = place }
    static func now() -> UInt64 { clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000 }

    /// Does it, hands it to the window server, and waits. `own`: how long this program itself was busy with it.
    private func step(_ look: String, _ what: String, _ seconds: Double, _ work: () -> Void) async {
        let from = Self.now(), before = Work.now()
        work()
        CATransaction.flush()
        await Task.yield()                                              // SwiftUI may do the rest in the next turn of the loop
        CATransaction.flush()
        let own = span(from, Self.now()) / 1000
        await pause(seconds)
        steps.append(Step(look: look, what: what, from: from, to: Self.now(), own: own, all: Work.now().since(before)))
    }
    /// Something under the panel that moves all the time, moved by the window server itself.
    private func mover(_ frame: NSRect) -> NSWindow {
        let window = Quiet(NSWindow.Level(level.rawValue - 1)), view = NSView(frame: NSRect(origin: .zero, size: frame.size)), band = CALayer()
        view.wantsLayer = true
        view.layer!.backgroundColor = NSColor.white.cgColor
        view.layer!.masksToBounds = true
        band.frame = CGRect(x: 0, y: -400, width: frame.width, height: frame.height + 400)
        for i in 0..<Int(band.frame.height / 40) { let line = CALayer(); line.frame = CGRect(x: 0, y: CGFloat(i) * 40, width: frame.width, height: 20); line.backgroundColor = NSColor(hue: CGFloat(i % 9) / 9, saturation: 0.8, brightness: 0.8, alpha: 1).cgColor; band.addSublayer(line) }
        let move = CABasicAnimation(keyPath: "position.y")
        move.byValue = 360; move.duration = 0.9; move.autoreverses = true; move.repeatCount = .infinity
        band.add(move, forKey: "move")
        view.layer!.addSublayer(band)
        window.contentView = view
        window.ignoresMouseEvents = true
        window.setFrame(frame, display: false)
        return window
    }
    private func close(_ window: NSWindow) { window.orderOut(nil); window.contentView = nil }

    func run(_ rounds: Int, _ recorder: Recorder? = Recorder()) async {
        let start = Self.now(), day = Date()
        print("glass against solid, \(rounds) rounds and a first one; about \(Int(Double(rounds + 1) * 10 + 16)) s. Do not touch the tablet.")
        if recorder == nil { print("This kernel has no debug.tb321fu_frames: only the program's own time is shown.") }
        var kept: [String: (window: Quiet, model: Model)] = [:], focus: [Double] = [], memory: [String] = []
        for look in ["glass", "solid"] {                                // as at login: built and warmed up, then not on the screen
            let model = Preview.model("tiles", glass: look == "glass"), before = footprint()
            await step(look, "warming up, at login", 0) { kept[look] = (Quiet.panel(model, place, level: level), model) }
            await kept[look]!.window.warm(model)
            model.moves = true
            await pause(0.5)
            memory.append(String(format: "%@ %.0f MB", look, footprint() - before))
        }
        for round in 0...rounds {
            for look in round % 2 == 0 ? ["glass", "solid"] : ["solid", "glass"] {
                let (window, model) = kept[look]!, first = round == 0 ? "first " : "", usual = Opening.wanted(nil, glass: look == "glass", reduceMotion: false)
                await step(look, first + "opening", 0.4) { window.appear(usual) }
                if look == "glass", window.canBecomeKey { focus.append(window.isKeyWindow ? window.waited * 1000 : .infinity) }
                for page in [Model.Page.keyboard, .tiles, .charge, .tiles] { await step(look, first + "page change", 0.45) { model.page = page } }
                if round > 0 { await step(look, "new reading at the top", 0.25) { model.status.now.watts = 5 + Double(round) / 10 } }
                window.orderOut(nil)
                await pause(0.2)
                for way in [Opening.slide, .fade] {
                    await step(look, first + "opening, " + way.rawValue, 0.4) { window.appear(way) }
                    window.orderOut(nil)
                    await pause(0.2)
                }
                let behind = mover(NSRect(x: place.maxX - 620, y: place.maxY - 560, width: 620, height: 560))
                behind.orderFrontRegardless()
                window.appear(.still)
                await pause(0.2)
                await step(look, first + "moving behind it", 0.6) {}
                window.orderOut(nil); close(behind)
                await pause(0.2)
            }
        }
        for look in ["none", "glass", "solid", "solid", "glass", "none"] {
            let frame = NSRect(x: place.maxX - 300, y: place.minY + place.height * 0.72 - 200, width: 300, height: 400), behind = mover(frame)
            behind.orderFrontRegardless()
            let handle = look == "none" ? nil : Preview.window("handle", glass: look == "glass", dark: nil, place, level: level) {}
            handle?.orderFrontRegardless()
            await pause(0.4)
            await step(look, "handle, moving behind it", 1.4) {}
            handle.map(close); close(behind)
        }
        await pause(0.3)
        for line in Self.report(steps, recorder?.stop()) { print(line) }
        if !focus.isEmpty { print("the focus came after, ms: " + focus.map { String(format: "%.0f", $0) }.joined(separator: " ") + " (inf: never, the glass was flat); the panel is seen from then on, at the latest after 100 ms") }
        await pause(0.5)
        let before = Work.now(), here = Self.now()
        await pause(2)
        print("memory of a panel that is kept: " + memory.joined(separator: ", ") + "; " + Work.now().words(since: before, seconds: span(here, Self.now()) / 1e6))
        for one in kept.values { close(one.window) }
        print(String(format: "all this took %.1f s by the uptime clock, %.1f s by the calendar", span(start, Self.now()) / 1e6, -day.timeIntervalSinceNow))
    }

    static func report(_ steps: [Step], _ record: (all: [Picture], lost: Int)?) -> [String] {
        var out: [String] = []
        func print(_ line: String) { out.append(line) }
        func middle(_ v: [Double]) -> Double { let s = v.sorted(); return s.isEmpty ? .nan : s.count % 2 == 1 ? s[s.count / 2] : (s[s.count / 2 - 1] + s[s.count / 2]) / 2 }
        func ms(_ v: Double) -> String { v.isNaN ? "      -" : String(format: "%7.1f", v) }
        func pad(_ s: String, _ n: Int) -> String { s.padding(toLength: n, withPad: " ", startingAt: 0) }
        if let record {
            print("pictures recorded: \(record.all.count)" + (record.lost > 0 ? ", MISSED \(record.lost)" : ""))
            let end = now()
            if let last = record.all.last(where: { $0.arrived > 0 }), !(0...120_000_000).contains(span(last.arrived, end)) { print("WARNING: the driver's clock is not this program's clock; the columns about pictures mean nothing.") }
        }
        print(pad("ms, middle (worst)", 26) + pad("look", 7) + "steps  own time        all work  first picture   pictures   late        longest gap     wait for graphics")
        var order: [String] = []
        for s in steps where !order.contains(s.what) { order.append(s.what) }
        for what in order.sorted(by: { !$0.hasPrefix("first") && $1.hasPrefix("first") }) {
            for look in ["glass", "solid", "none"] {
                let own = steps.filter { $0.what == what && $0.look == look }
                if own.isEmpty { continue }
                var line = pad(what, 26) + pad(look, 7) + pad("\(own.count)", 5) + ms(middle(own.map(\.own))) + " (" + ms(own.map(\.own).max() ?? .nan).trimmingCharacters(in: .whitespaces) + ")"
                line = pad(line, 54) + ms(middle(own.compactMap(\.all)))
                if let record {
                    let j = own.map { Judged(record.all, from: $0.from, to: $0.to) }, count = j.reduce(0) { $0 + $1.pictures }, late = j.reduce(0) { $0 + $1.late }, firsts = j.compactMap(\.first)
                    line = pad(line, 64) + (what.contains("moving") ? "      -" : ms(middle(firsts)) + " (" + ms(firsts.max() ?? .nan).trimmingCharacters(in: .whitespaces) + ")")
                    line = pad(line, 80) + pad("\(count)", 10) + pad(count == 0 ? "-" : String(format: "%d (%.1f %%)", late, 100 * Double(late) / Double(count)), 14)
                    line = pad(line, 104) + ms(middle(j.map(\.longest))) + " (" + ms(j.map(\.longest).max() ?? .nan).trimmingCharacters(in: .whitespaces) + ")"
                    line = pad(line, 120) + ms(middle(j.filter { $0.pictures > 0 }.map(\.wait)))
                }
                print(line)
            }
        }
        print("own time: until this program had handed it over. all work: its work in the whole step, also afterwards, - when the system counted backwards. first picture: from the step until its first picture is on the panel. late: over 12.5 ms after the one before. \"first\" rows: the very first time each look was shown.")
        return out
    }
}
