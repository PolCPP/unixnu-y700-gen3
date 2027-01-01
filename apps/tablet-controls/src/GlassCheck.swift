// SPDX-License-Identifier: BSD-2-Clause-Patent
// Is it this app or the graphics driver? The same pattern twice, side by side, and on it the same pieces of glass: on the left the system's plain NSGlassEffectView, on the right this app's.
//   tablet-controls --preview --page glass [--dark] [--seconds 20]     both halves should be alike. The left one wrong: the driver. Only the right one wrong: this app.
//   tablet-controls --preview --pattern [--page tiles ...]             the panel itself over that pattern
import SwiftUI

/// Straight lines and plain colours show best what glass does to them. It repeats every `Pattern.wide` points.
struct Pattern: View {
    static let wide: CGFloat = 384
    var dark = false
    var body: some View {
        Canvas { c, size in
            let line = dark ? Color.white : .black
            c.fill(Path(CGRect(origin: .zero, size: size)), with: .color(dark ? Color(white: 0.08) : .white))
            for x in stride(from: 0, to: size.width, by: 24) { c.fill(Path(CGRect(x: x, y: 0, width: 2, height: size.height)), with: .color(line.opacity(0.6))) }
            for y in stride(from: 0, to: size.height, by: 24) { c.fill(Path(CGRect(x: 0, y: y, width: size.width, height: 2)), with: .color(line.opacity(0.3))) }
            var i = 0
            for y in stride(from: 30, to: size.height, by: 104) {
                for x in stride(from: CGFloat(i * 149 % 384) - Self.wide, to: size.width, by: Self.wide) { c.fill(Path(ellipseIn: CGRect(x: x, y: y, width: 72, height: 72)), with: .color(Color(hue: Double(i) * 0.17, saturation: 0.95, brightness: 0.9))) }
                i += 1
            }
        }
    }
}
struct GlassCheck: View {
    static let size = NSSize(width: Pattern.wide * 2, height: 560)
    private struct Plain: NSViewRepresentable {
        let radius: CGFloat, tint: NSColor?, size: CGSize
        func makeNSView(context _: Context) -> NSGlassEffectView { let v = NSGlassEffectView(); v.cornerRadius = radius; v.tintColor = tint; v.contentView = NSView(); return v }
        func updateNSView(_: NSGlassEffectView, context _: Context) {}
        func sizeThatFits(_: ProposedViewSize, nsView _: NSGlassEffectView, context _: Context) -> CGSize? { size }
    }
    private static let pieces: [(name: String, size: CGSize, radius: CGFloat, tint: Bool)] = [("tile", CGSize(width: 268, height: 88), 22, false), ("tinted", CGSize(width: 268, height: 88), 22, true), ("page", CGSize(width: 268, height: 180), 34, false), ("round", CGSize(width: 48, height: 48), 24, false)]
    private func column(_ title: String, _ own: Bool) -> some View {
        VStack(spacing: 24) {
            Text(title).font(.system(size: 15, weight: .semibold)).padding(4).background(Color(nsColor: .windowBackgroundColor))
            ForEach(Self.pieces, id: \.name) { p in
                if !own { Plain(radius: p.radius, tint: p.tint ? .systemBlue : nil, size: p.size) }
                else { GlassEffectContainer(spacing: Look.merge) { ours(p) } }        // each by itself, as in the panel a page is: together the largest piece decides how much all of them blur
            }
        }.frame(width: Pattern.wide, height: Self.size.height, alignment: .top).padding(.top, 8)
    }
    @ViewBuilder private func ours(_ p: (name: String, size: CGSize, radius: CGFloat, tint: Bool)) -> some View {
        if p.tint { Color.clear.frame(width: p.size.width, height: p.size.height).glassEffect(.regular.tint(Color(nsColor: .systemBlue)), in: RoundedRectangle(cornerRadius: p.radius, style: .continuous)) }
        else { Color.clear.frame(width: p.size.width, height: p.size.height).modifier(Plate(shape: RoundedRectangle(cornerRadius: p.radius, style: .continuous))).environment(\.glassy, true) }
    }
    var body: some View { HStack(spacing: 0) { column("NSGlassEffectView", false); column("Tablet Controls", true) }.frame(width: Self.size.width, height: Self.size.height, alignment: .top) }
}
