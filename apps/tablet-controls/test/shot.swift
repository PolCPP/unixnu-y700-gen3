// SPDX-License-Identifier: BSD-2-Clause-Patent
// Draws the solid look into PNG files with made-up readings. No window is ever shown: shot OUT-FOLDER ADD-ONS-FOLDER. The glass look: photo.swift
import SwiftUI

@MainActor func draw(_ name: String, _ reading: Reading, _ page: Model.Page = .tiles, size: NSSize = NSSize(width: 1280, height: 776), dark: Bool = false) {
    let model = Model()
    model.take(reading)
    let ground = dark ? Color(white: 0.17) : Color(white: 0.945)
    let view = NSHostingView(rootView: Root(model: model, face: Face(page, model.now), ground: ground).background(LinearGradient(colors: dark ? [.indigo.opacity(0.5), .black] : [.teal.opacity(0.6), .orange.opacity(0.35)], startPoint: .topLeading, endPoint: .bottomTrailing)))
    view.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
    view.frame = NSRect(origin: .zero, size: size)
    let window = NSWindow(contentRect: view.frame, styleMask: .borderless, backing: .buffered, defer: true)     // never ordered in
    window.contentView = view
    window.appearance = view.appearance
    for _ in 0..<3 { view.layoutSubtreeIfNeeded(); RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.03)) }
    let picture = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
    view.cacheDisplay(in: view.bounds, to: picture)
    try! picture.representation(using: .png, properties: [:])!.write(to: URL(filePath: CommandLine.arguments[1]).appending(path: name + ".png"))
}
@MainActor func picture(_ name: String, _ view: NSView, _ size: NSSize) {
    view.frame = NSRect(origin: .zero, size: size)
    let window = NSWindow(contentRect: view.frame, styleMask: .borderless, backing: .buffered, defer: true)
    window.appearance = NSAppearance(named: .aqua); window.contentView = view; view.layoutSubtreeIfNeeded(); RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.1))
    let map = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
    view.cacheDisplay(in: view.bounds, to: map)
    try! map.representation(using: .png, properties: [:])!.write(to: URL(filePath: CommandLine.arguments[1]).appending(path: name + ".png"))
}
@main struct Shot {
    @MainActor static func main() {
        NSApplication.shared.setActivationPolicy(.prohibited)
        var all = Reading.example(); all.addons = AddOn.all(in: URL(filePath: CommandLine.arguments[2])) { _, _ in nil }; if !all.addons.isEmpty { all.addons[0].on = true }
        draw("1-all-light", all)
        draw("2-all-dark", all, dark: true)
        draw("3-upright-light", all, size: NSSize(width: 800, height: 1256))
        draw("4-upright-dark", all, size: NSSize(width: 800, height: 1256), dark: true)
        var few = Reading(); few.rotation = .init(follows: false); few.version = all.version; few.keyboard = .init()
        draw("5-few-tiles", few)
        var busy = all
        busy.rotation!.locked = true; busy.keyboard!.shown = true; busy.full = 103; busy.cover = true; busy.addons = []
        busy.rays = .init(apps: [.init(id: "a", name: "Chess Royal", on: true), .init(id: "b", name: "Blender", on: true), .init(id: "c", name: "Zed", on: false)])
        draw("6-busy-dark", busy, dark: true)
        draw("7-page-keyboard", all, .keyboard)
        draw("8-page-charging-dark", all, .charge, dark: true)
        draw("9-page-pin", all, .pin)
        draw("10-page-add-on", all, all.addons.first.map { .addon($0.id) } ?? .tiles)
        draw("11-page-ray-tracing-dark", busy, .rays, dark: true)
        draw("12-page-more", all, .more)
        draw("13-small-screen", all, size: NSSize(width: 960, height: 576))
        var bad = all; bad.keyboard!.running = false; bad.pin = .init(on: false, rescued: true); bad.note = "Not switched: Operation not permitted"; bad.addons[0].on = false; bad.curve = 0
        draw("14-trouble", bad)
        picture("15-pin-window", NSHostingView(rootView: PinView(preview: true).background(Color(white: 0.93))), NSSize(width: 600, height: 420))
        picture("16-handle", Handle(frame: NSRect(x: 0, y: 0, width: 26, height: 112), glass: false), NSSize(width: 26, height: 112))
        let (before, during) = (footprint(), { () -> Double in let m = Model(); m.take(all); let v = NSHostingView(rootView: Root(model: m, face: Face(.tiles, all), ground: Color.gray)); v.frame.size = NSSize(width: 1280, height: 776); v.layoutSubtreeIfNeeded(); return footprint() }())
        print(String(format: "memory of this drawing program: %.0f MB before one more panel, %.0f MB with it", before, during))
    }
}
