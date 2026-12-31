// SPDX-License-Identifier: BSD-2-Clause-Patent
// The windows of the panel and the handle: they never take the focus.
import Combine
import SwiftUI

/// Never takes the focus: the text field below keeps it, so the touch keyboard can be called for it.
final class Quiet: NSPanel {
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }
    init(_ level: NSWindow.Level) {
        super.init(contentRect: .zero, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: true)
        isOpaque = false
        hasShadow = false
        hidesOnDeactivate = false
        isReleasedWhenClosed = false
        animationBehavior = .none
        self.level = level
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
    }
}
final class FirstTap<Content: View>: NSHostingView<Content> {
    override func acceptsFirstMouse(for _: NSEvent?) -> Bool { true }
}
/// All pages of the panel, each in a view of its own that stays, one of them seen. Another page is there at once, because nothing has to be built or measured for it.
final class Deck: NSView {
    private let model: Model
    private(set) var made: [Model.Page: (face: Face, view: NSView)] = [:]
    private var listening: [AnyCancellable] = []
    private(set) var page: Model.Page?
    init(_ model: Model) {
        self.model = model
        super.init(frame: .zero)
        wantsLayer = true
        listening = [model.$page.sink { [weak self] in self?.turn(to: $0) }, model.$now.sink { [weak self] new in
            guard let self, let page, let face = made[page]?.face else { return }
            face.now = new
        }]
    }
    required init?(coder _: NSCoder) { nil }
    func turn(to new: Model.Page) {
        if new == page { return }
        let next = made[new] ?? {
            let face = Face(new, model.now), view = FirstTap(rootView: Root(model: model, face: face, ground: Blur()))
            view.isHidden = true
            view.frame = bounds
            view.autoresizingMask = [.width, .height]
            addSubview(view)
            return (face, view)
        }()
        made[new] = next
        if next.face.now != model.now { next.face.now = model.now }
        next.view.isHidden = false
        next.view.layoutSubtreeIfNeeded()
        page.map { made[$0]?.view.isHidden = true }
        page = new
    }
}
struct Blur: NSViewRepresentable {
    func makeNSView(context _: Context) -> NSVisualEffectView {
        let view = NSVisualEffectView()
        view.material = .menu
        view.blendingMode = .behindWindow
        view.state = .active
        let edge: CGFloat = 34, side = edge * 2 + 1
        let mask = NSImage(size: NSSize(width: side, height: side), flipped: false) { NSColor.black.setFill(); NSBezierPath(roundedRect: $0, xRadius: edge, yRadius: edge).fill(); return true }
        mask.capInsets = NSEdgeInsets(top: edge, left: edge, bottom: edge, right: edge)
        mask.resizingMode = .stretch
        view.maskImage = mask
        return view
    }
    func updateNSView(_: NSVisualEffectView, context _: Context) {}
}

/// Glass or solid, as the person's settings are now.
func glassNow(_ store: UserDefaults = .standard) -> Bool {
    let s = NSWorkspace.shared
    return glassWanted(store.string(forKey: "Look"), reduceTransparency: s.accessibilityDisplayShouldReduceTransparency, increaseContrast: s.accessibilityDisplayShouldIncreaseContrast, reduceMotion: s.accessibilityDisplayShouldReduceMotion)
}
extension Quiet {
    /// Above the touch keyboard, whose own bubbles reach three levels over its window. The panel needs no typing, so it may lie over the keyboard and have its full height.
    static let overKeyboard = NSWindow.Level(Int(CGWindowLevelForKey(.assistiveTechHighWindow)) + 4)
    /// The panel's window: clear, over the whole of `place`, so that a tap beside the card closes it.
    static func panel(_ model: Model, _ place: NSRect, level: NSWindow.Level = overKeyboard) -> Quiet {
        let new = Quiet(level)
        new.backgroundColor = .clear
        new.ignoresMouseEvents = false                                  // said aloud, a window gets the taps on its clear parts too
        new.contentView = Deck(model)
        new.setFrame(place, display: false)
        return new
    }
    func appear(_ way: Opening) {
        ignoresMouseEvents = false
        alphaValue = way == .fade ? 0 : 1
        orderFrontRegardless()
        switch way {
        case .still: break
        case .fade: NSAnimationContext.runAnimationGroup { $0.duration = way.takes; self.animator().alphaValue = 1 }
        case .slide:                                                    // moved by the window server, whatever this program does meanwhile
            let move = CABasicAnimation(keyPath: "transform.translation.y")
            move.fromValue = 10; move.toValue = 0; move.duration = way.takes; move.timingFunction = CAMediaTimingFunction(name: .easeOut)
            contentView?.layer?.add(move, forKey: "open")
        }
    }
    /// Goes through all pages once, so that they are built and the window server has drawn each: for a moment on the screen, but as good as invisible, and no tap meets it.
    /// Ends early when its task is cancelled, because the panel is being opened.
    @MainActor func warm(_ model: Model) async {
        if isVisible { return }
        ignoresMouseEvents = true
        alphaValue = 0.01
        orderFrontRegardless()
        for page in [.tiles] + pages(model.now) + [.tiles] {
            model.page = page
            CATransaction.flush()
            await pause(0.05)
            if Task.isCancelled { return }
        }
        orderOut(nil)
    }
    /// Should the system hand taps on clear parts to what is below after all, a breath of black keeps them here.
    func keepTaps() {
        if isVisible, NSWindow.windowNumber(at: NSPoint(x: frame.minX + 8, y: frame.midY), belowWindowWithWindowNumber: 0) != windowNumber { backgroundColor = NSColor(white: 0, alpha: 0.01) }
    }
    /// Below the menu bar; without one, the whole screen.
    static func place(on screen: NSScreen) -> NSRect {
        var all = screen.frame
        all.size.height = screen.visibleFrame.maxY - all.minY
        return all
    }
}
func builtInScreen() -> NSScreen? {
    NSScreen.screens.first { ($0.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber).map { CGDisplayIsBuiltin($0.uint32Value) != 0 } ?? false } ?? NSScreen.main
}
