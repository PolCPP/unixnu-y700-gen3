// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the kernel says about charging, power and speed. Charging and Kernel are Turn Screen's (../turn-screen/charge.swift).
import Foundation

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
        guard var now = Int32(exactly: value) else { return EINVAL }      // a kept setting may hold anything
        return sysctlbyname(name, nil, nil, &now, MemoryLayout<Int32>.size) == 0 ? 0 : errno
    }
    /// May this person set the switch? Asked with one byte instead of four: the kernel first looks who asks (EPERM) and only then at the number, which is too short (EINVAL).
    /// So nothing is ever set by asking.
    static func mayWrite(_ name: String) -> Bool {
        guard number(name) != nil else { return false }
        var short: UInt8 = 0
        return sysctlbyname(name, nil, nil, &short, 1) != 0 && errno == EINVAL
    }
}

/// kern.tb321fu_power, taken apart. Pure, for the test.
struct Power: Equatable {
    var watts = 0.0, percent = 0.0, online = false      // watts: what the whole tablet uses

    init?(_ text: String) {
        func number(after word: String) -> Int? {
            guard let at = text.range(of: word) else { return nil }
            return Int(text[at.upperBound...].prefix { $0.isNumber || $0 == "-" })
        }
        guard let round = number(after: "round "), round > 0, let sum = number(after: ", sum "), let charge = number(after: " uAh, "), let online = number(after: ", online "),
              (0...100_000).contains(sum), (0...10_000).contains(charge) else { return nil }
        watts = Double(sum) / 1000; percent = Double(charge) / 100; self.online = online == 1
    }
}
/// The battery's temperature at the end of kern.tb321fu_charge ("..., 3100 cC"); nil when it makes no sense.
func batteryDegrees(_ text: String) -> Double? {
    guard text.hasSuffix(" cC"), let word = text.dropLast(3).split(separator: " ").last, let hundredths = Int(word), hundredths != 0, (-2000...9000).contains(hundredths) else { return nil }
    return Double(hundredths) / 100
}
