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
var keyboardSideMargin: CGFloat { round(setting("SideMargin", 0, 0...72) * keyboardScale) }
var keyboardBottomMargin: CGFloat { round(setting("BottomMargin", 0, 0...80) * keyboardScale) }
var keyboardBottomPadding: CGFloat { round(setting("BottomPadding", 3, 2...40) * keyboardScale) }
var keyboardGaps: CGFloat { setting("Gaps", 1, 0...1.75) }
var keyboardLetters: CGFloat { setting("Letters", 1, 0.6...1.8) }
var keyboardBarLetters: CGFloat { min(keyboardLetters, 1.2) }   // the bar over the keys has a fixed height
var keyboardSidePadding: CGFloat { round(min(setting("SidePadding", 3, 2...40), max(2, 72 - setting("SideMargin", 0, 0...72))) * keyboardScale) }

/// Split: each half's part of the width. Between the halves nothing is drawn, and touches there go to what is behind.
let keyboardHalf: CGFloat = 0.428

func updateKeyboardScale(for screen: NSSize) {
    keyboardScale = min(max(min(screen.width, screen.height) / 672, 0.7), 4)
}

/// Docked and split: side to side; the height from the width, so that the keys keep their shape, and never too much of the screen.
func keyboardSize(for screen: NSSize) -> NSSize {
    let w = screen.width - 2 * keyboardSideMargin
    let landscape = screen.width > screen.height
    let h = landscape ? min(max(w * 0.265, screen.height * 0.335), screen.height * 0.44) : min(w * 0.46, screen.height * 0.36)
    let least = (8 + 44 + 7 + 3 * 7 * keyboardGaps + 4 * 26) * keyboardScale + keyboardBottomPadding   // bar, gaps and four rows that can be hit
    return NSSize(width: round(w), height: round(min(max(h * setting("Height", 1, 0.6...1.6), least), screen.height * 0.6)))
}

/// Where the buttons of the bar over the keys go: from the left, a spacer or the words take what is left. Split: a row in each half.
func topBarPlaces(_ all: [OPDTopBarItem], width: CGFloat, split: Bool, pad: CGFloat, gap: CGFloat) -> [(item: OPDTopBarItem, x: CGFloat, width: CGFloat)] {
    func least(_ i: OPDTopBarItem) -> CGFloat { i.minWidth * keyboardScale * (i.action == .spacer ? 1 : max(1, keyboardBarLetters)) }
    func sum(_ s: ArraySlice<OPDTopBarItem>) -> CGFloat { s.reduce(0) { $0 + least($1) } }
    func row(_ s: ArraySlice<OPDTopBarItem>, from: CGFloat, width: CGFloat) -> [(item: OPDTopBarItem, x: CGFloat, width: CGFloat)] {
        let room = max(0, width - pad * 2 - gap * CGFloat(max(0, s.count - 1))), shrink = min(1, room / max(1, sum(s)))
        let flexible = s.filter(\.isFlexible), extra = flexible.isEmpty ? 0 : (room - sum(s) * shrink) / CGFloat(flexible.count)
        var x = from + pad + (flexible.isEmpty && from > 0 ? room - sum(s) * shrink : 0)
        return s.map { i in
            let w = least(i) * shrink + (i.isFlexible ? extra : 0)
            defer { x += w + gap }
            return (i, x, w)
        }
    }
    guard split else { return row(all[...], from: 0, width: width) }
    let half = round(width * keyboardHalf)
    // What stands left of the spacer goes to the left half; without a spacer between them, one half of the buttons each. What finds no place moves over.
    var cut = all.firstIndex { $0.action == .spacer } ?? (all.count + 1) / 2
    if cut == 0 { cut = all.count / 2 }
    while cut > 1, sum(all[..<cut]) + gap * CGFloat(cut - 1) > half - pad * 2, sum(all[..<cut]) > sum(all[cut...]) { cut -= 1 }
    return row(all[..<cut], from: 0, width: half) + row(all[cut...], from: width - half, width: half)
}
