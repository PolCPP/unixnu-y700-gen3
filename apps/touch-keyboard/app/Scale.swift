// SPDX-License-Identifier: BSD-2-Clause-Patent
// The keyboard's sizes, all from the size of the screen in points, so that any screen and any resolution gets a keyboard that fits.
import AppKit

/// 1 on the OPPO Pad Mini (672 x 1008 points), for which the letters, gaps and bars were drawn.
nonisolated(unsafe) private(set) var keyboardScale: CGFloat = 1
var keyboardMargin: CGFloat { round(6 * keyboardScale) }

/// Settings, in points of the original's screen: defaults write local.touch-keyboard SideMargin 6 (beside the keyboard), SidePadding 8 (beside
/// the keys), BottomMargin, BottomPadding (the same below), and as parts of the usual size Height 1.1, Gaps 0.8 and Letters 1.1. They count the next time the keyboard is shown.
private func setting(_ name: String, _ usual: CGFloat, _ range: ClosedRange<CGFloat>) -> CGFloat {
    guard let n = UserDefaults.standard.object(forKey: name) as? NSNumber else { return usual }
    return min(max(CGFloat(truncating: n), range.lowerBound), range.upperBound)
}
var keyboardSideMargin: CGFloat { round(setting("SideMargin", 0, 0...80) * keyboardScale) }
var keyboardBottomMargin: CGFloat { round(setting("BottomMargin", 0, 0...80) * keyboardScale) }
var keyboardBottomPadding: CGFloat { round(setting("BottomPadding", 3, 0...40) * keyboardScale) }
var keyboardGaps: CGFloat { setting("Gaps", 1, 0...2) }
var keyboardLetters: CGFloat { setting("Letters", 1, 0.6...1.8) }
var keyboardSidePadding: CGFloat { round(setting("SidePadding", 3, 0...40) * keyboardScale) }

func updateKeyboardScale(for screen: NSSize) {
    keyboardScale = min(max(min(screen.width, screen.height) / 672, 0.7), 4)
}

/// Docked and split: side to side; the height from the width, so that the keys keep their shape, and never too much of the screen.
func keyboardSize(for screen: NSSize) -> NSSize {
    let w = screen.width - 2 * keyboardSideMargin
    let landscape = screen.width > screen.height
    let h = landscape ? min(max(w * 0.265, screen.height * 0.335), screen.height * 0.44) : min(w * 0.46, screen.height * 0.36)
    return NSSize(width: round(w), height: round(min(h * setting("Height", 1, 0.6...1.6), screen.height * 0.6)))
}
