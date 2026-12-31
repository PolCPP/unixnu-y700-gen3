// SPDX-License-Identifier: BSD-2-Clause-Patent
// Draws the app's icon, three sliders on a blue ground: icon OUT.iconset
import AppKit
let out = URL(filePath: CommandLine.arguments[1])
try! FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)
for size in [16, 32, 128, 256, 512] { for scale in [1, 2] {
    let n = CGFloat(size * scale), c = CGContext(data: nil, width: size * scale, height: size * scale, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.scaleBy(x: n / 100, y: n / 100)
    c.addPath(CGPath(roundedRect: CGRect(x: 10, y: 10, width: 80, height: 80), cornerWidth: 19, cornerHeight: 19, transform: nil)); c.clip()
    c.drawLinearGradient(CGGradient(colorsSpace: nil, colors: [CGColor(red: 0.24, green: 0.52, blue: 0.96, alpha: 1), CGColor(red: 0.12, green: 0.28, blue: 0.70, alpha: 1)] as CFArray, locations: nil)!, start: CGPoint(x: 0, y: 90), end: CGPoint(x: 0, y: 10), options: [])
    c.setLineCap(.round); c.setLineWidth(5); c.setStrokeColor(.white); c.setFillColor(.white)
    for (y, x) in [(68.0, 62.0), (50.0, 38.0), (32.0, 56.0)] { c.move(to: CGPoint(x: 26, y: y)); c.addLine(to: CGPoint(x: 74, y: y)); c.strokePath(); c.fillEllipse(in: CGRect(x: x - 7, y: y - 7, width: 14, height: 14)) }
    let name = "icon_\(size)x\(size)" + (scale == 2 ? "@2x" : "") + ".png"
    try! NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!.write(to: out.appending(path: name))
} }
