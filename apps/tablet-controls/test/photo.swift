// SPDX-License-Identifier: BSD-2-Clause-Patent
// Photographs the glass look: photo OUT-FOLDER (photo window: only the check whether a window like the keyboard's is found). Glass is made by the window server, so there must be real windows: a made-up desktop and the panel over it, both of this program,
// below the wallpaper where nobody sees them, never with the focus. Only these windows are photographed, by their numbers. Never asks for a permission: without one it says so and ends.
// Then it measures how far the words stand out from the glass under them (WCAG contrast; 4.5 is the usual least for small words, 3 for large ones).
import SwiftUI

typealias Shoot = @convention(c) (CGRect, CFArray, UInt32) -> Unmanaged<CGImage>?      // public, but no longer offered to Swift; enough for a test
let shoot = dlsym(dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_LAZY), "CGWindowListCreateImageFromArray").map { unsafeBitCast($0, to: Shoot.self) }

enum Desk: String, CaseIterable { case bright, dark, busy, keyboard }
struct Desktop: View {
    let desk: Desk
    var body: some View {
        GeometryReader { room in
            switch desk {
            case .bright: words(.white, .black)
            case .dark: words(Color(white: 0.06), Color(white: 0.85))
            case .keyboard:                     // the touch keyboard, made up, over the lower part
                words(Color(white: 0.06), Color(white: 0.85)).frame(width: room.size.width, height: room.size.height, alignment: .topLeading).clipped().overlay(alignment: .bottom) {
                    VStack(spacing: 6) { ForEach(["1234567890", "qwertyuiop", "asdfghjkl;", "zxcvbnm,./", "      "], id: \.self) { row in HStack(spacing: 8) { ForEach(Array(row.enumerated()), id: \.offset) { key in
                        Text(String(key.element)).font(.system(size: 24)).foregroundStyle(.white).frame(maxWidth: .infinity, maxHeight: .infinity).background(Color(white: 0.34), in: .rect(cornerRadius: 9)) } } } }.padding(6).frame(height: 339).background(Color(white: 0.13))
                }
            case .busy:
                ZStack {
                    LinearGradient(colors: [.orange, .pink, .indigo, .teal], startPoint: .topLeading, endPoint: .bottomTrailing)
                    Canvas { c, size in
                        var n: UInt64 = 7
                        func next(_ most: CGFloat) -> CGFloat { n = n &* 6364136223846793005 &+ 1442695040888963407; return CGFloat(n >> 40) / CGFloat(1 << 24) * most }
                        for _ in 0..<260 {
                            let s = 20 + next(90), r = CGRect(x: next(size.width) - 40, y: next(size.height) - 40, width: s, height: s)
                            c.fill(next(1) > 0.5 ? Path(ellipseIn: r) : Path(roundedRect: r, cornerRadius: 6), with: .color(next(1) > 0.7 ? .white : next(1) > 0.6 ? .black : Color(hue: next(1), saturation: 0.9, brightness: 0.4 + next(0.6))))
                        }
                    }
                }
            }
        }
    }
    private func words(_ ground: Color, _ ink: Color) -> some View {        // a page full of writing
        ZStack { ground; VStack(alignment: .leading, spacing: 9) { ForEach(0..<60) { i in Text(String(repeating: "Plain words on a page, line \(i). ", count: 9)).font(.system(size: 17, weight: i % 7 == 0 ? .bold : .regular)).foregroundStyle(ink).lineLimit(1).fixedSize() } } }.clipped()
    }
}
/// How light each point of a picture is (WCAG), once for the whole picture.
struct Lights {
    let wide: Int, all: [Float]
    init(_ image: CGImage) {
        wide = image.width
        var raw = [UInt8](repeating: 0, count: image.width * image.height * 4)
        CGContext(data: &raw, width: image.width, height: image.height, bitsPerComponent: 8, bytesPerRow: image.width * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
            .draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
        let table = (0..<256).map { v -> Float in let x = Float(v) / 255; return x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4) }
        all = (0..<image.width * image.height).map { 0.2126 * table[Int(raw[$0 * 4])] + 0.7152 * table[Int(raw[$0 * 4 + 1])] + 0.0722 * table[Int(raw[$0 * 4 + 2])] }
    }
    func part(_ r: CGRect) -> [Float] {         // points from the top left
        (Int(r.minY * 2)..<Int(r.maxY * 2)).flatMap { y in all[(y * wide + Int(r.minX * 2))..<(y * wide + Int(r.maxX * 2))] }.sorted()
    }
    /// The words in `words` against the glass in `beside`, a part of the same tile without words. The words' own strokes are the darkest (or lightest) 1 %, the glass its least helpful 2 %.
    func contrast(_ words: CGRect, _ beside: CGRect, dark: Bool) -> Double {
        let w = part(words), g = part(beside)
        return dark ? Double((g[g.count / 50] + 0.05) / (w[w.count / 100] + 0.05)) : Double((w[w.count - 1 - w.count / 100] + 0.05) / (g[g.count - 1 - g.count / 50] + 0.05))
    }
}
@main struct Photo {
    @MainActor static func window(_ low: NSWindow.Level) {
        // Is the keyboard's window found among all windows? With one of this program at the low level.
        let keys = Quiet(low); keys.setFrame(NSRect(x: 80, y: 80, width: 60, height: 30), display: true); keys.backgroundColor = .gray; keys.collectionBehavior = [.stationary, .ignoresCycle, .fullScreenNone]
        // The window server says so a moment after it has the window, on a busy Mac later; how long that took is printed. The panel asks about a window that has long been there.
        func found(_ wanted: Bool) -> (Bool, Double) {
            let start = ProcessInfo.processInfo.systemUptime
            while true {
                RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05))
                let now = KeyboardTalk.isShown(KeyboardTalk.windows(), [getpid()], level: low.rawValue), took = ProcessInfo.processInfo.systemUptime - start
                if now == wanted || took > 5 { return (now, took) }
            }
        }
        let not = found(false); keys.orderFrontRegardless(); let there = found(true)
        var steady = 0; for _ in 0..<100 { if KeyboardTalk.isShown(KeyboardTalk.windows(), [getpid()], level: low.rawValue) { steady += 1 } }
        keys.orderOut(nil); let after = found(false)
        print(String(format: "a window like the keyboard's is found: \(there.0) after %.2f s, then \(steady) times of 100; must be false: \(not.0) \(after.0)", there.1))
    }
    @MainActor static func main() {
        guard CGPreflightScreenCaptureAccess(), let shoot else { print("glass NOT photographed: this terminal may not take pictures, and it does not ask"); return }
        let app = NSApplication.shared
        app.setActivationPolicy(.prohibited)
        if CommandLine.arguments.contains("window") { return window(Preview.under) }      // only this check, some seconds
        let low = Preview.under, folder = URL(filePath: CommandLine.arguments[1])
        func desktop(_ desk: Desk, _ frame: NSRect) -> NSWindow {
            let w = Quiet(NSWindow.Level(low.rawValue - 1))
            w.isOpaque = true; w.backgroundColor = .black; w.contentView = NSHostingView(rootView: Desktop(desk: desk)); w.setFrame(frame, display: true); w.ignoresMouseEvents = true
            return w
        }
        func take(_ name: String, _ page: String, _ desk: Desk, dark: Bool, _ size: NSSize = NSSize(width: 1280, height: 776), glass: Bool = true, alpha: CGFloat = 1) -> NSBitmapImageRep? {
            let place = NSRect(x: 60, y: 60, width: size.width, height: size.height), back = desktop(desk, place), front = Preview.window(page, glass: glass, dark: dark, place, level: low) {}
            for w in [back, front] { w.collectionBehavior = [.stationary, .ignoresCycle, .fullScreenNone]; w.orderFrontRegardless() }
            front.alphaValue = alpha
            RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.35))
            var ids = [front, back].map { UnsafeRawPointer(bitPattern: UInt($0.windowNumber)) }
            defer { for w in [front, back] { w.orderOut(nil); w.contentView = nil } }
            guard let image = shoot(CGRect(x: place.minX, y: NSScreen.screens[0].frame.height - place.maxY, width: size.width, height: size.height), CFArrayCreate(nil, &ids, ids.count, nil), 1 << 3)?.takeRetainedValue() else { print("no picture:", name); return nil }
            let map = NSBitmapImageRep(cgImage: image)
            try! map.representation(using: .png, properties: [:])!.write(to: folder.appending(path: name + ".png"))
            return map
        }
        // where words and free glass are on the tiles page at 1280 points: the card is 580 wide, 12 from the right and the top, 16 inside
        let left: CGFloat = 1280 - 12 - 580 + 16, first: CGFloat = 12 + 16 + 52 + 12, step: CGFloat = 100, half: CGFloat = 280
        var worst = (99.0, ""), worstLarge = (99.0, "")
        for desk in Desk.allCases { for dark in [false, true] {
            let name = "\(desk)-\(dark ? "dark" : "light")"
            guard let map = take("tiles-" + name, "tiles", desk, dark: dark) else { continue }
            let lights = Lights(map.cgImage!); var line = name + ":"
            for (what, column, row) in [("Rotation", 0, 0), ("Keyboard", 0, 1), ("Automatic (on)", 1, 1), ("Charging (on)", 0, 2), ("Full speed", 1, 2), ("Lock now", 0, 3), ("Cover", 1, 3), ("Plugins", 0, 4)] {
                let x = left + CGFloat(column) * half, y = first + CGFloat(row) * step, free = CGRect(x: x + 84, y: y + 6, width: 140, height: 9)
                let ink = !dark && !what.hasSuffix("(on)"), large = lights.contrast(CGRect(x: x + 82, y: y + 16, width: 90, height: 26), free, dark: ink), small = lights.contrast(CGRect(x: x + 82, y: y + 47, width: 110, height: 16), free, dark: ink)
                if large < worstLarge.0 { worstLarge = (large, name + " " + what) }
                if small < worst.0 { worst = (small, name + " " + what) }
                line += String(format: " %@ %.1f/%.1f", what, large, small)
            }
            let top = (1280 - 12 - 580 + 16, CGFloat(28)), free = CGRect(x: CGFloat(top.0) + 101, y: top.1 + 6, width: 6, height: 40)
            print(line + String(format: "; top line %.1f", lights.contrast(CGRect(x: CGFloat(top.0) + 110, y: top.1 + 8, width: 150, height: 36), free, dark: !dark)))
        } }
        print(String(format: "contrast, worst place: large words %.1f (%@), small words %.1f (%@)", worstLarge.0, worstLarge.1, worst.0, worst.1))
        _ = take("page-keyboard-keyboard-dark", "keyboard", .keyboard, dark: true); _ = take("busy-tiles-dark", "busy", .busy, dark: true); _ = take("trouble-light", "trouble", .busy, dark: false)
        for (page, desk, dark) in [("keyboard", Desk.busy, false), ("charging", .busy, true), ("pin", .bright, false), ("plugins", .dark, true), ("plugins", .bright, false), ("plugin", .busy, false), ("ray-tracing", .busy, true), ("more", .busy, false), ("keyboard", .dark, true), ("charging", .bright, false)] { _ = take("page-\(page)-\(desk)-\(dark ? "dark" : "light")", page, desk, dark: dark) }
        for desk in [Desk.bright, .dark, .busy] { _ = take("handle-\(desk)", "handle", desk, dark: desk == .dark, NSSize(width: 200, height: 300)); _ = take("button-\(desk)", "button", desk, dark: desk == .dark, NSSize(width: 200, height: 300)); _ = take("pin-window-\(desk)", "pin-window", desk, dark: desk == .dark, NSSize(width: 700, height: 480)) }
        _ = take("upright", "tiles", .busy, dark: false, NSSize(width: 800, height: 860)); _ = take("small-screen", "tiles", .busy, dark: true, NSSize(width: 960, height: 440))
        _ = take("half-open", "tiles", .busy, dark: false, alpha: 0.5); _ = take("solid-for-comparison", "tiles", .busy, dark: false, glass: false)

        // The kept panel: is the very first picture whole, the glass too, and does a page turned to by a tap come whole and leave no pressed button behind?
        for dark in [false, true] {
            let place = NSRect(x: 60, y: 60, width: 1280, height: 776), back = desktop(.busy, place), model = Preview.model("tiles", glass: true), panel = Quiet.panel(model, place, level: low)
            panel.appearance = NSAppearance(named: dark ? .darkAqua : .aqua); for w in [back, panel] { w.collectionBehavior = [.stationary, .ignoresCycle, .fullScreenNone] }; back.orderFrontRegardless()
            func rest(_ s: Double) { RunLoop.main.run(until: Date(timeIntervalSinceNow: s)) }
            func now() -> [Float] {
                var ids = [panel, back].map { UnsafeRawPointer(bitPattern: UInt($0.windowNumber)) }
                return shoot(CGRect(x: place.minX, y: NSScreen.screens[0].frame.height - place.maxY, width: 1280, height: 776), CFArrayCreate(nil, &ids, 2, nil), 1 << 3).map { Lights($0.takeRetainedValue()).all } ?? []
            }
            func same(_ a: [Float], _ b: [Float]) -> Bool { !a.isEmpty && a.count == b.count && zip(a, b).reduce(0) { $0 + (abs($1.0 - $1.1) > 0.02 ? 1 : 0) } < 1000 }     // of four million points
            func tap(_ x: CGFloat, _ y: CGFloat) { for (kind, wait) in [(NSEvent.EventType.leftMouseDown, 0.08), (.leftMouseUp, 0.03)] {
                panel.sendEvent(NSEvent.mouseEvent(with: kind, location: NSPoint(x: x, y: place.height - y), modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: panel.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); rest(wait) } }
            var done = false; Task { @MainActor in await panel.warm(model); done = true }; while !done { rest(0.05) }; rest(0.2)
            let empty = now(); panel.appear(.still); CATransaction.flush(); rest(0.012); let first = now(); rest(0.5); let later = now()
            tap(960, 236); let page = now(), turned = model.page == .keyboard; rest(0.3); let pageLater = now(); tap(716, 52); let again = now()
            print("kept panel, \(dark ? "dark" : "light"): first picture whole \(same(first, later)), page after a tap \(turned && same(page, pageLater)), back as before \(model.page == .tiles && same(again, later)); must be false: \(same(empty, first)) \(same(page, first))")
            panel.orderOut(nil); back.orderOut(nil)
        }

        window(low)

        // Does a window with a clear background still get the taps beside the card? Asked of the window server, nothing is tapped.
        let place = NSRect(x: 60, y: 60, width: 1280, height: 776), front = Preview.window("tiles", glass: true, dark: false, place, level: low) {}
        front.orderFrontRegardless(); RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.3))
        let above = (CGWindowListCopyWindowInfo([.optionOnScreenAboveWindow], CGWindowID(front.windowNumber)) as? [[String: Any]] ?? []).last?[kCGWindowNumber as String] as? Int ?? 0
        print("tap beside the card goes to the panel:", NSWindow.windowNumber(at: NSPoint(x: place.minX + 8, y: place.midY), belowWindowWithWindowNumber: above) == front.windowNumber)
        front.ignoresMouseEvents = true; RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.1))
        print("the same question when it takes no taps at all (must be false):", NSWindow.windowNumber(at: NSPoint(x: place.minX + 8, y: place.midY), belowWindowWithWindowNumber: above) == front.windowNumber)
        front.orderOut(nil)
    }
}
