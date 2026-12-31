// SPDX-License-Identifier: BSD-2-Clause-Patent
// Turn Screen's buttons for Control Center: lock the rotation, turn the picture by hand. After the OPPO Pad Mini project's OPDTouchControlWidget.swift.
// The extension runs in a sandbox: it tells the app with a notification and reads one small file that the app keeps.
import AppIntents
import SwiftUI
import WidgetKit

/// Not Task.sleep: without `tb-clock=1` Swift takes the tablet's 19.2 MHz clock for one of 24 MHz, and its sleep ends late by a quarter of the time since the start.
private func wait(_ seconds: Double) async {
    await withCheckedContinuation { rest in DispatchQueue.global().asyncAfter(deadline: .now() + seconds) { rest.resume() } }
}
private func isLocked() -> Bool {
    guard let home = getpwuid(getuid())?.pointee.pw_dir else { return false }
    return (try? String(contentsOfFile: String(cString: home) + "/Library/Application Support/TurnScreen/state", encoding: .utf8)) == "locked"
}
private func tell(_ word: String) {
    DistributedNotificationCenter.default().postNotificationName(.init("local.turnscreen.ask"), object: word, userInfo: nil, deliverImmediately: true)
}

struct LockRotationIntent: SetValueIntent {
    static let title: LocalizedStringResource = "Lock Rotation"
    static let description = IntentDescription("Keeps the picture as it is when the tablet is turned.")
    @Parameter(title: "Locked") var value: Bool
    func perform() async throws -> some IntentResult {
        tell(value ? "lock" : "unlock")
        for _ in 0..<20 where isLocked() != value { await wait(0.025) }   // the system reads the value again right after this
        return .result()
    }
}
struct TurnIntent: AppIntent {
    static let title: LocalizedStringResource = "Turn Screen"
    static let description = IntentDescription("Turns the picture a quarter to the right.")
    func perform() async throws -> some IntentResult {
        tell("turn")
        return .result()
    }
}

struct LockProvider: ControlValueProvider {
    var previewValue: Bool { false }
    func currentValue() async throws -> Bool { isLocked() }
}
struct LockControl: ControlWidget {
    var body: some ControlWidgetConfiguration {
        StaticControlConfiguration(kind: "local.turnscreen.lock", provider: LockProvider()) { locked in
            ControlWidgetToggle("Lock Rotation", isOn: locked, action: LockRotationIntent()) { on in
                Label(on ? "Locked" : "Automatic", systemImage: on ? "lock.rotation" : "lock.rotation.open")
            }
        }
        .displayName("Lock Rotation")
        .description("Keeps the picture as it is when the tablet is turned.")
    }
}
struct TurnControl: ControlWidget {
    var body: some ControlWidgetConfiguration {
        StaticControlConfiguration(kind: "local.turnscreen.turn") {
            ControlWidgetButton(action: TurnIntent()) { Label("Turn Screen", systemImage: "rotate.right") }
        }
        .displayName("Turn Screen")
        .description("Turns the picture a quarter to the right.")
    }
}
@main struct Controls: WidgetBundle {
    var body: some Widget { LockControl(); TurnControl() }
}
