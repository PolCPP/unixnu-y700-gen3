// SPDX-License-Identifier: BSD-2-Clause-Patent
// The answer to "dump", for programs like Tablet Controls. Ask with the distributed notification org.unixnu.opdkbd.Command, object "dump";
// the answer is org.unixnu.opdkbd.State, its object a line of JSON. Only settings and the place on the screen: nothing typed, nor where.
import AppKit

@available(macOS 26.0, *)
extension OPDKeyboardController {
    func answerState() {
        let f = currentPanelFrame
        let state: [String: Any] = ["visible": isVisible, "trusted": AXIsProcessTrusted(), "mode": presentationMode.rawValue, "arrows": landscapeLayoutStyle == .pro,
            "autoPopup": autoPopupEnabled, "extSilence": silenceOnExternalKeyboard, "capsule": showEdgeCapsule, "quickType": quickTypeEnabled, "sound": keySoundEnabled,
            "hasExternalKeyboard": bridge?.hasExternalHardwareKeyboard ?? false, "frame": [f.minX, f.minY, f.width, f.height]]
        guard let d = try? JSONSerialization.data(withJSONObject: state, options: .sortedKeys) else { return }
        DistributedNotificationCenter.default().postNotificationName(.init("org.unixnu.opdkbd.State"), object: String(decoding: d, as: UTF8.self), userInfo: nil, deliverImmediately: true)
    }
}
