// Draws the keyboard for several screens into one picture: ./sizetest.sh OUT.png
import AppKit
_ = NSApplication.shared
MainActor.assumeIsolated {
  @MainActor func shot(_ sw: CGFloat, _ sh: CGFloat, _ mode: Int, _ out: CGFloat) -> NSImage {   // mode 0 docked, 1 split, 2 floating, 3 docked with arrows
    let scr = NSSize(width: sw, height: sh); updateKeyboardScale(for: scr)
    let s = mode == 2 ? NSSize(width: 352 * keyboardScale, height: 258 * keyboardScale) : keyboardSize(for: scr), k = out / sh
    let c = NSView(frame: NSRect(origin: .zero, size: scr)); c.wantsLayer = true; c.layer?.backgroundColor = NSColor(white: 0.25, alpha: 1).cgColor
    let x = mode == 2 ? sw - s.width - 16 : (sw - s.width) / 2, y = keyboardMargin, th = (mode == 2 ? 38 : 44) * keyboardScale
    let v = OPDMultiTouchKeyView(frame: NSRect(x: x + (mode == 2 ? 4 : 1), y: y + 4, width: s.width - (mode == 2 ? 8 : 2), height: s.height - 8 - th))
    v.isPortrait = sh >= sw; v.isSplitLayout = mode == 1; v.isCompactFloating = mode == 2; v.landscapeStyle = mode == 3 ? .pro : .comfort
    let t = OPDTopBarView(frame: NSRect(x: x + (mode == 2 ? 4 : 1), y: y + s.height - 4 - th, width: s.width - (mode == 2 ? 8 : 2), height: th)); t.isFloating = mode == 2
    c.addSubview(v); c.addSubview(t); v.rebuildLayout()
    let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(sw * k), pixelsHigh: Int(out), bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    r.size = scr; c.cacheDisplay(in: c.bounds, to: r); print(Int(sw), Int(sh), mode, s, "scale", keyboardScale)
    let i = NSImage(size: NSSize(width: sw * k, height: out)); r.size = i.size; i.addRepresentation(r); return i
  }
  let list: [(CGFloat, CGFloat, Int)] = [(1280, 800, 0), (1920, 1200, 0), (2560, 1600, 3), (1024, 640, 1), (1280, 800, 2), (1008, 672, 0), (800, 1280, 0), (1600, 2560, 0)]
  let all = NSImage(size: NSSize(width: 1680, height: 1300)); let ims = list.map { shot($0.0, $0.1, $0.2, 420) }
  all.lockFocus(); NSColor.black.setFill(); NSRect(x: 0, y: 0, width: 1680, height: 1300).fill()
  var x: CGFloat = 0, y: CGFloat = 870
  for i in ims { if x + i.size.width > 1680 { x = 0; y -= 430 }; i.draw(at: NSPoint(x: x, y: y), from: .zero, operation: .copy, fraction: 1); x += i.size.width + 10 }
  all.unlockFocus()
  try! NSBitmapImageRep(data: all.tiffRepresentation!)!.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[1]))
}
