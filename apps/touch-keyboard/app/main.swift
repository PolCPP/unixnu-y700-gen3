// SPDX-License-Identifier: BSD-2-Clause-Patent
// Touch Keyboard: an on-screen keyboard for a tablet with macOS, in the menu bar. The keyboard itself is the OPPO Pad Mini project's.
import AppKit

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    let bridge = OPDTouchBridge()
    var keyboard: OPDKeyboardController!, focus: OPDFocusMonitor!, item: NSStatusItem!
    var waiting: Timer?

    func applicationDidFinishLaunching(_ note: Notification) {
        if UserDefaults.standard.object(forKey: "KbdShowEdgeCapsule") == nil { UserDefaults.standard.set(true, forKey: "KbdShowEdgeCapsule") }
        keyboard = OPDKeyboardController(bridge: bridge)
        focus = OPDFocusMonitor(keyboard: keyboard, bridge: bridge)
        keyboard.focusMonitor = focus
        keyboard.onManualDismiss = { [weak focus] in focus?.noteManualDismiss() }
        keyboard.onAutoPopupSettingChanged = { [weak focus] _ in focus?.refreshSettingAndTrust() }
        bridge.onExternalKeyboardChanged = { [weak self] on in
            self?.keyboard.notifyExternalKeyboardChanged(on)
            if on && self?.keyboard.silenceOnExternalKeyboard == true { self?.keyboard.hide() }
        }
        bridge.start()
        keyboard.start()
        focus.start()

        item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        item.button?.image = NSImage(systemSymbolName: "keyboard", accessibilityDescription: "Touch Keyboard")
        item.menu = NSMenu()
        item.menu?.delegate = self
        if !AXIsProcessTrusted() {
            _ = AXIsProcessTrustedWithOptions(["AXTrustedCheckOptionPrompt": true] as CFDictionary)
            waiting = Timer.scheduledTimer(withTimeInterval: 2, repeats: true) { [weak self] t in
                guard AXIsProcessTrusted() else { return }
                t.invalidate()
                MainActor.assumeIsolated { self?.focus.refreshSettingAndTrust() }
            }
        }
    }
    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        func add(_ title: String, on: Bool = false, _ action: @escaping @MainActor () -> Void) {
            let i = Item(title: title, action: #selector(Item.fire), keyEquivalent: "")
            i.target = i; i.run = action; i.state = on ? .on : .off
            menu.addItem(i)
        }
        if !AXIsProcessTrusted() {
            add("Allow it to type…") { NSWorkspace.shared.open(URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility")!) }
            menu.addItem(.separator())
        }
        guard let k = keyboard else { return }
        add(k.isVisible ? "Hide keyboard" : "Show keyboard") { k.toggle() }
        menu.addItem(.separator())
        for m in [OPDKeyboardPresentationMode.docked, .floating, .split] { add(m.label, on: k.presentationMode == m) { k.presentationMode = m } }
        menu.addItem(.separator())
        for s in [OPDLandscapeLayoutStyle.comfort, .pro] { add(s.label, on: k.landscapeLayoutStyle == s) { k.landscapeLayoutStyle = s } }
        menu.addItem(.separator())
        add("Show when a text field is tapped", on: k.autoPopupEnabled) { k.autoPopupEnabled.toggle() }
        add("Stay away while a keyboard is connected", on: k.silenceOnExternalKeyboard) { k.silenceOnExternalKeyboard.toggle() }
        add("Handle at the edge of the screen", on: k.showEdgeCapsule) { k.showEdgeCapsule.toggle() }
        add("Word suggestions", on: k.quickTypeEnabled) { k.quickTypeEnabled.toggle() }
        add("Key clicks", on: k.keySoundEnabled) { k.keySoundEnabled.toggle() }
        menu.addItem(.separator())
        add("Quit") { NSApp.terminate(nil) }
    }
    func applicationWillTerminate(_ note: Notification) { bridge.clearAllKeys() }
}
@MainActor
final class Item: NSMenuItem {
    var run: (@MainActor () -> Void)?
    @objc func fire() { run?() }
}

let app = NSApplication.shared
let delegate = MainActor.assumeIsolated { AppDelegate() }
app.delegate = delegate
app.setActivationPolicy(.accessory)
app.run()
