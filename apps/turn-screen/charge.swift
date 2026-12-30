// SPDX-License-Identifier: BSD-2-Clause-Patent
// The "Charging" icon: passthrough and the charge limit of the battery driver (kern.tb321fu_charge_bypass, _limit; the reading is kern.tb321fu_charge).
// The kernel forgets both at a restart, so the choice is kept here and written again at login. Without those switches in the kernel: no icon, no write.
import AppKit

/// The driver's own line about itself, taken apart. Pure, for the test.
struct Charging: Equatable {
    var own = 0, system = 0, passthrough = false, hold = "no", confirmed = "unknown", gaveUp = false, percent = -1, status = 0, online = false

    init?(_ text: String) {
        func after(_ word: String) -> Substring? {
            guard let at = text.range(of: word) else { return nil }
            return text[at.upperBound...].prefix { $0.isLetter || $0.isNumber || $0 == "-" }
        }
        guard let own = after("(own ").flatMap({ Int($0) }), let system = after(", macOS ").flatMap({ Int($0) }), let way = after("), passthrough "),
              let hold = after("; hold "), let confirmed = after(", confirmed "), let status = after(" %, status ").flatMap({ Int($0) }), let online = after(", online "),
              let percent = text.range(of: " %, status ").flatMap({ Int(text[..<$0.lowerBound].split(separator: " ").last ?? "") }) else { return nil }
        self.own = own; self.system = system < 100 ? system : 0; passthrough = way == "1"; self.hold = String(hold); self.confirmed = String(confirmed)
        gaveUp = text.contains("GAVE UP"); self.percent = percent; self.status = status; self.online = online == "1"
    }
    var limit: Int { [own, system].filter { $0 > 0 }.min() ?? 0 }
    var resting: Bool { confirmed == "paused" }
    var line: String {
        if percent < 0 { return "Battery not read yet" }
        if !online { return limit > 0 || passthrough ? "Waiting for the charger, \(percent) %" : "On battery, \(percent) %" }
        if resting { return hold == "passthrough" ? "Resting at \(percent) %, passthrough" : "Resting at \(percent) %, limit \(limit) %" }
        if gaveUp && hold != "no" { return "The charger refuses to pause, \(percent) %" }
        if hold != "no" { return "Pausing at \(percent) %" }
        let now = status == 1 ? "Charging, \(percent) %" : status == 4 ? "Full, \(percent) %" : "Not charging, \(percent) %"
        return passthrough ? now + ", passthrough starts above 20 %" : now
    }
}

enum Kernel {
    static func text(_ name: String) -> String? {
        var size = 0
        guard sysctlbyname(name, nil, &size, nil, 0) == 0, size > 0 else { return nil }
        var bytes = [UInt8](repeating: 0, count: size + 64)
        size = bytes.count
        guard sysctlbyname(name, &bytes, &size, nil, 0) == 0 else { return nil }
        return String(decoding: bytes.prefix(size).prefix { $0 != 0 }, as: UTF8.self)
    }
    static func number(_ name: String) -> Int? {
        var value: Int32 = 0, size = MemoryLayout<Int32>.size
        return sysctlbyname(name, &value, &size, nil, 0) == 0 ? Int(value) : nil
    }
    /// 0 or the error. Only a switch that is there is written.
    static func write(_ name: String, _ value: Int) -> Int32 {
        guard number(name) != nil else { return ENOENT }
        var now = Int32(value)
        return sysctlbyname(name, nil, nil, &now, MemoryLayout<Int32>.size) == 0 ? 0 : errno
    }
}

final class Charge: NSObject, NSMenuDelegate {
    private static let limitName = "kern.tb321fu_charge_limit", wayName = "kern.tb321fu_charge_bypass"
    private let store = UserDefaults.standard, first = NSMenuItem(title: "", action: nil, keyEquivalent: "")
    private var item: NSStatusItem?, open: Timer?, trouble: Int32 = 0
    private var owed: [(name: String, value: Int)] = []             // the kept choice, until the kernel has it

    func start() {
        if let limit = store.object(forKey: "ChargeLimit") as? Int { owed.append((Self.limitName, limit)) }
        if let way = store.object(forKey: "ChargePassthrough") as? Bool { owed.append((Self.wayName, way ? 1 : 0)) }
        tick()
        let timer = Timer(timeInterval: 20, repeats: true) { [weak self] _ in self?.tick() }
        timer.tolerance = 5
        RunLoop.main.add(timer, forMode: .common)
    }
    private func tick() {
        guard let now = Kernel.text("kern.tb321fu_charge").flatMap(Charging.init) else { item?.isVisible = false; return }
        owed.removeAll { let error = Kernel.write($0.name, $0.value); return error == 0 || error == EINVAL }
        if item == nil {
            let made = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength), menu = NSMenu()
            made.autosaveName = "charge"
            menu.delegate = self
            menu.autoenablesItems = false
            made.menu = menu
            item = made
        }
        item?.isVisible = true
        show(now)
    }
    private func show(_ now: Charging) {
        first.title = trouble == 0 ? now.line : "Not switched: " + String(cString: strerror(trouble))
        item?.button?.image = NSImage(systemSymbolName: now.resting ? "powerplug.fill" : "powerplug", accessibilityDescription: "Charging")
        item?.button?.toolTip = now.line
    }
    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        guard let now = Kernel.text("kern.tb321fu_charge").flatMap(Charging.init) else { return }
        func add(_ title: String, _ action: Selector?, _ tag: Int = 0, on: Bool = false) {
            let entry = menu.addItem(withTitle: title, action: action, keyEquivalent: "")
            entry.target = self
            entry.tag = tag
            entry.state = on ? .on : .off
            entry.isEnabled = action != nil
        }
        add("Charging", nil)
        first.isEnabled = false
        menu.addItem(first)
        show(now)
        menu.addItem(.separator())
        add("Passthrough: battery rests, charger feeds the tablet", #selector(turnPassthrough), now.passthrough ? 0 : 1, on: now.passthrough)
        menu.addItem(.separator())
        for limit in Set([0, 80, 90, now.own]).sorted() {
            add(limit == 0 ? "Charge limit: off" : "Charge limit: \(limit) %", #selector(chooseLimit), limit, on: limit == now.own)
        }
        if now.system > 0 { add("System Settings has a limit too: \(now.system) %", nil) }
    }
    func menuWillOpen(_: NSMenu) {                                   // the line follows while one looks at it
        let timer = Timer(timeInterval: 1, repeats: true) { [weak self] _ in
            if let now = Kernel.text("kern.tb321fu_charge").flatMap(Charging.init) { self?.show(now) }
        }
        RunLoop.main.add(timer, forMode: .common)
        open = timer
    }
    func menuDidClose(_: NSMenu) { open?.invalidate(); open = nil; trouble = 0 }
    @objc private func turnPassthrough(_ sender: NSMenuItem) { set(Self.wayName, sender.tag) { self.store.set(sender.tag == 1, forKey: "ChargePassthrough") } }
    @objc private func chooseLimit(_ sender: NSMenuItem) { set(Self.limitName, sender.tag) { self.store.set(sender.tag, forKey: "ChargeLimit") } }
    private func set(_ name: String, _ value: Int, keep: () -> Void) {
        owed.removeAll { $0.name == name }                          // the new choice counts, not the kept one
        trouble = Kernel.write(name, value)
        if trouble == 0 { keep() } else { NSSound.beep() }
        for wait in [1.5, 5] { DispatchQueue.main.asyncAfter(deadline: .now() + wait) { [weak self] in self?.tick() } }
    }
}

func testCharging() {
    func text(_ own: Int, _ system: Int, _ way: Int, _ hold: String, _ is: String, _ more: String, _ percent: Int, _ status: Int, _ online: Int) -> Charging? {
        Charging("limit 80 (own \(own), macOS \(system) flags 0x2), passthrough \(way), keep asleep 1; hold \(hold), confirmed \(`is`), firmware not asked\(more); "
            + "sent 1 acknowledged 1 refused 0 lost 0; \(percent) %, status \(status), online \(online), battery -900 mA out, port 5000 mV 2000 mA, 3100 cC")
    }
    precondition(Charging("") == nil && Charging("limit 80") == nil)
    precondition(text(80, 0, 0, "limit", "paused", "", 80, 3, 1)?.line == "Resting at 80 %, limit 80 %")
    precondition(text(90, 80, 0, "limit", "paused", "", 81, 3, 1)?.line == "Resting at 81 %, limit 80 %")
    precondition(text(0, 100, 0, "no", "charging", "", 63, 1, 1).map { $0.system == 0 && $0.limit == 0 && $0.line == "Charging, 63 %" } == true)
    precondition(text(0, 0, 1, "passthrough", "paused", "", 55, 3, 1).map { $0.passthrough && $0.resting && $0.line == "Resting at 55 %, passthrough" } == true)
    precondition(text(0, 0, 1, "no", "charging", "", 12, 1, 1)?.line == "Charging, 12 %, passthrough starts above 20 %")
    precondition(text(80, 0, 0, "no", "charging", "", 70, 2, 0)?.line == "Waiting for the charger, 70 %")
    precondition(text(0, 0, 0, "no", "charging", "", 70, 2, 0)?.line == "On battery, 70 %")
    precondition(text(0, 0, 1, "passthrough", "charging", ", GAVE UP", 70, 1, 1)?.line == "The charger refuses to pause, 70 %")
    precondition(text(0, 0, 1, "passthrough", "unknown", "", 70, 1, 1)?.line == "Pausing at 70 %")
    precondition(text(0, 0, 0, "no", "unknown", "", -1, 0, 0)?.line == "Battery not read yet")
    precondition(NSImage(systemSymbolName: "powerplug", accessibilityDescription: nil) != nil && NSImage(systemSymbolName: "powerplug.fill", accessibilityDescription: nil) != nil)
    precondition(Kernel.write("kern.no_such_switch_here", 1) == ENOENT)
}
