// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the keyboard needs from the tablet. Keys go out as macOS's own keyboard events, which the user allows under Privacy & Security,
// Accessibility: no driver has to take key presses from programs.
import AppKit
import Carbon
import IOKit.hid
import IOKit.hidsystem

@MainActor
final class OPDTouchBridge {
    let mode: UInt32 = 1
    var onTouchScreenEdge: ((Bool, Double, Double) -> Void)?
    var onExternalKeyboardChanged: ((Bool) -> Void)?
    private(set) var hasExternalHardwareKeyboard = false
    var builtinDisplayID: UInt32 { opdResolveBuiltinDisplayID() }

    private var mods: UInt8 = 0, keys: [UInt8] = []
    private var repeating: Timer?
    private var screen: IOHIDManager?
    private var port: IONotificationPortRef?
    private var iterators: [io_iterator_t] = []
    private var fingers = false
    private let source = CGEventSource(stateID: .hidSystemState)

    // MARK: keys
    // The Mac's code of each key of the USB keyboard page, from 0x04.
    private static let codes: [UInt16] = [
        0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6,       // A to Z
        18, 19, 20, 21, 23, 22, 26, 28, 25, 29, 36, 53, 51, 48, 49, 27, 24, 33, 30, 42, 42, 41, 39, 50, 43, 47, 44, 57, // 1 to Caps Lock
        122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111, 105, 107, 113, 114, 115, 116, 117, 119, 121, 124, 123, 125, 126]
    // Control, Shift, Option, Command, left then right.
    private static let modifiers: [(UInt16, CGEventFlags, UInt64)] = [
        (59, .maskControl, 0x1), (56, .maskShift, 0x2), (58, .maskAlternate, 0x20), (55, .maskCommand, 0x8),
        (62, .maskControl, 0x2000), (60, .maskShift, 0x4), (61, .maskAlternate, 0x40), (54, .maskCommand, 0x10)]

    private var flags: CGEventFlags {
        var f: UInt64 = 0
        for (i, m) in Self.modifiers.enumerated() where mods & (1 << i) != 0 { f |= m.1.rawValue | m.2 }
        if CGEventSource.flagsState(.hidSystemState).contains(.maskAlphaShift) { f |= CGEventFlags.maskAlphaShift.rawValue }
        return CGEventFlags(rawValue: f)
    }
    private func post(_ usage: UInt8, _ down: Bool, again: Bool = false) {
        guard usage >= 4, Int(usage) - 4 < Self.codes.count else { return }
        if usage == 0x39 { if down && !again { toggleCapsLock() }; return }
        guard let e = CGEvent(keyboardEventSource: source, virtualKey: Self.codes[Int(usage) - 4], keyDown: down) else { return }
        var f = flags
        if usage >= 0x4f && usage <= 0x52 { f.formUnion([.maskNumericPad, .maskSecondaryFn]) } else if (usage >= 0x3a && usage <= 0x45) || (usage >= 0x49 && usage <= 0x4e) { f.insert(.maskSecondaryFn) }
        e.flags = f
        if again { e.setIntegerValueField(.keyboardEventAutorepeat, value: 1) }
        e.post(tap: .cghidEventTap)
    }
    @discardableResult
    func sendKeyStateMods(_ newMods: UInt8, keys pointer: UnsafePointer<UInt8>?, count: UInt32) -> Bool {
        let now: [UInt8] = pointer.map { p in (0..<Int(count)).map { p[$0] }.filter { $0 != 0 } } ?? []
        for k in keys where !now.contains(k) { post(k, false) }
        for (i, m) in Self.modifiers.enumerated() where (mods ^ newMods) & (1 << i) != 0 {
            let down = newMods & (1 << i) != 0
            mods = down ? mods | (1 << i) : mods & ~(1 << i)
            if let e = CGEvent(keyboardEventSource: source, virtualKey: m.0, keyDown: down) { e.flags = flags; e.post(tap: .cghidEventTap) }
        }
        let new = now.filter { !keys.contains($0) }
        for k in new { post(k, true) }
        keys = now
        if !new.isEmpty || now.isEmpty { repeating?.invalidate(); repeating = nil }
        if let last = new.last, NSEvent.keyRepeatDelay > 0 {
            let every = max(0.02, NSEvent.keyRepeatInterval)
            let t = Timer(fire: Date(timeIntervalSinceNow: NSEvent.keyRepeatDelay), interval: every, repeats: true) { [weak self] _ in
                MainActor.assumeIsolated { if let self, self.keys.contains(last) { self.post(last, true, again: true) } }
            }
            RunLoop.main.add(t, forMode: .common)
            repeating = t
        }
        return true
    }
    @discardableResult
    func clearAllKeys() -> Bool { sendKeyStateMods(0, keys: nil, count: 0) }

    private func toggleCapsLock() {
        let s = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(kIOHIDSystemClass))
        defer { IOObjectRelease(s) }
        var c: io_connect_t = 0
        guard IOServiceOpen(s, mach_task_self_, UInt32(kIOHIDParamConnectType), &c) == KERN_SUCCESS else { return }
        defer { IOServiceClose(c) }
        var on = false
        if IOHIDGetModifierLockState(c, Int32(kIOHIDCapsLockState), &on) == KERN_SUCCESS { IOHIDSetModifierLockState(c, Int32(kIOHIDCapsLockState), !on) }
    }
    // The only one the keyboard sends is "next keyboard layout": the globe key.
    @discardableResult
    func sendConsumerTap(_ usage: UInt16) -> Bool {
        guard usage == 0x029d else { return false }
        for down in [true, false] { CGEvent(keyboardEventSource: source, virtualKey: 179, keyDown: down)?.post(tap: .cghidEventTap) }
        return true
    }
    // Rectangles for their touch pad mode; here the fingers always are fingers.
    @discardableResult func clearDirectTouchRect() -> Bool { true }
    @discardableResult func syncLogicalPanelFrame(_ f: NSRect, inScreenFrame s: NSRect, rotationDeg r: Int32) -> Bool { true }
    @discardableResult func syncSecondaryLogicalPanelFrame(_ f: NSRect, inScreenFrame s: NSRect, rotationDeg r: Int32) -> Bool { true }

    // MARK: devices
    func start() {
        // The first finger down and the last one up, from the touch screen itself: macOS tells other programs nothing of its touches.
        let m = IOHIDManagerCreate(kCFAllocatorDefault, IOOptionBits(kIOHIDOptionsTypeNone))
        IOHIDManagerSetDeviceMatching(m, [kIOHIDVendorIDKey: 0x1af4, kIOHIDProductIDKey: 0x5453, kIOHIDPrimaryUsagePageKey: 0x0d] as CFDictionary)
        IOHIDManagerRegisterInputReportCallback(m, { context, _, _, _, id, bytes, length in
            guard let context, id == 1, length >= 49 else { return }
            var place: (Double, Double)?
            for s in 0..<8 where bytes[1 + s * 6] & 1 != 0 && place == nil {
                let p = 1 + s * 6
                place = (Double(Int(bytes[p + 2]) | Int(bytes[p + 3]) << 8) / 32767, Double(Int(bytes[p + 4]) | Int(bytes[p + 5]) << 8) / 32767)
            }
            let me = Unmanaged<OPDTouchBridge>.fromOpaque(context).takeUnretainedValue()
            MainActor.assumeIsolated { me.touched(place) }
        }, Unmanaged.passUnretained(self).toOpaque())
        IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetMain(), CFRunLoopMode.commonModes.rawValue)
        let opened = IOHIDManagerOpen(m, IOOptionBits(kIOHIDOptionsTypeNone))
        opdKbdPerfLog("[bridge] touch screen \(opened == kIOReturnSuccess ? "open" : String(opened, radix: 16))")
        screen = m

        // Keyboards come and go in the device tree; none of them is opened.
        let p = IONotificationPortCreate(kIOMainPortDefault)
        IONotificationPortSetDispatchQueue(p, .main)
        port = p
        let changed: IOServiceMatchingCallback = { context, iterator in
            while case let s = IOIteratorNext(iterator), s != 0 { IOObjectRelease(s) }
            guard let context else { return }
            let me = Unmanaged<OPDTouchBridge>.fromOpaque(context).takeUnretainedValue()
            DispatchQueue.main.async { MainActor.assumeIsolated { me.countKeyboards() } }
        }
        for kind in [kIOMatchedNotification, kIOTerminatedNotification] {
            var it: io_iterator_t = 0
            IOServiceAddMatchingNotification(p, kind, IOServiceMatching(kIOHIDDeviceKey), changed, Unmanaged.passUnretained(self).toOpaque(), &it)
            while case let s = IOIteratorNext(it), s != 0 { IOObjectRelease(s) }
            iterators.append(it)
        }
        countKeyboards()
    }
    private var last = (0.0, 0.0)
    private func touched(_ place: (Double, Double)?) {
        let down = place != nil
        if let place {
            // The panel's own upright picture, turned as the display is.
            let (x, y) = place
            switch Int(CGDisplayRotation(opdResolveBuiltinDisplayID()).rounded()) {
            case 90: last = (y, 1 - x)
            case 180: last = (1 - x, 1 - y)
            case 270: last = (1 - y, x)
            default: last = (x, y)
            }
        }
        guard down != fingers else { return }
        fingers = down
        onTouchScreenEdge?(down, last.0, last.1)
    }
    private func countKeyboards() {
        var it: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(kIOHIDDeviceKey), &it) == KERN_SUCCESS else { return }
        defer { IOObjectRelease(it) }
        var found = false
        while case let s = IOIteratorNext(it), s != 0 {
            func value(_ k: String) -> Any? { IORegistryEntryCreateCFProperty(s, k as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() }
            let product = value(kIOHIDProductKey) as? String ?? ""
            if value(kIOHIDPrimaryUsagePageKey) as? Int == 1, value(kIOHIDPrimaryUsageKey) as? Int == 6, product != "Console keyboard" { found = true }
            IOObjectRelease(s)
        }
        guard found != hasExternalHardwareKeyboard else { return }
        hasExternalHardwareKeyboard = found
        onExternalKeyboardChanged?(found)
    }
}

// The tablet's own screen, also while another one is connected.
func opdResolveBuiltinDisplayID() -> CGDirectDisplayID {
    var ids = [CGDirectDisplayID](repeating: 0, count: 8), n: UInt32 = 0
    guard CGGetOnlineDisplayList(8, &ids, &n) == .success else { return CGMainDisplayID() }
    return ids.prefix(Int(n)).first { CGDisplayIsBuiltin($0) != 0 } ?? CGMainDisplayID()
}
@MainActor
func opdBuiltinNSScreen(displayID: UInt32 = 0) -> NSScreen? {
    let id = displayID != 0 ? displayID : opdResolveBuiltinDisplayID()
    return NSScreen.screens.first { ($0.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value == id } ?? NSScreen.screens.first
}
