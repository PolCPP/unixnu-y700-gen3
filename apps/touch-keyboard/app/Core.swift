// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pieces of the OPPO Pad Mini project's OPDInteractionCore.swift and OPDLockScreenPolicyCore.swift that its keyboard uses.
import Foundation
import QuartzCore

let keyboardLog = ProcessInfo.processInfo.environment["TOUCH_KEYBOARD_LOG"] != nil
func opdKbdPerfLog(_ msg: String) {
    guard keyboardLog else { return }
    print(String(format: "[%.3f] ", CACurrentMediaTime()) + msg)
    fflush(stdout)
}

public func opdQuartzToAppKitRect(_ quartzRect: CGRect, primaryScreenMaxY: CGFloat) -> CGRect {
    guard !quartzRect.isNull else { return .zero }
    return CGRect(
        x: quartzRect.origin.x,
        y: primaryScreenMaxY - quartzRect.origin.y - quartzRect.size.height,
        width: quartzRect.size.width,
        height: quartzRect.size.height
    )
}

public struct OPDDoubleTapDetector {
    private var lastDownTime: Double = -1.0
    private var lastDownLocation: CGPoint = .zero

    public init() {}

    public mutating func reset() {
        lastDownTime = -1.0
        lastDownLocation = .zero
    }

    public mutating func recordMouseDown(
        timestamp: Double,
        location: CGPoint,
        clickCount: Int,
        maxInterval: Double = 0.45,
        maxDistance: CGFloat = 28.0
    ) -> Bool {
        if clickCount >= 2 {
            reset()
            return clickCount == 2
        }
        let dt = timestamp - lastDownTime
        let dist = hypot(location.x - lastDownLocation.x, location.y - lastDownLocation.y)
        if lastDownTime >= 0.0 && dt >= 0.02 && dt <= maxInterval && dist <= maxDistance {
            reset()
            return true
        }
        lastDownTime = timestamp
        lastDownLocation = location
        return false
    }
}

public func opdPointMatchesFocusedInput(
    clickPoint: CGPoint,
    focusedFrame: CGRect,
    tolerance: CGFloat = 16.0
) -> Bool {
    if focusedFrame.isNull || focusedFrame.isEmpty || focusedFrame.width <= 1.0 || focusedFrame.height <= 1.0 {
        return true
    }
    return focusedFrame.insetBy(dx: -tolerance, dy: -tolerance).contains(clickPoint)
}

public enum OPDSessionLockSnapshot: Equatable, Sendable {
    case valid(onConsole: Bool, screenIsLocked: Bool)
    case unknown

    /// Parses a `CGSessionCopyCurrentDictionary()` result into a typed snapshot.
    /// - Returns `.unknown` if `dict` is `nil`, lacks `kCGSSessionOnConsoleKey`, or carries a
    ///   malformed `CGSSessionScreenIsLocked` value.
    /// - Note: macOS omits `CGSSessionScreenIsLocked` when an active Aqua session is unlocked
    ///   and sets it to `true`/`1` while locked, so absence of that key in a valid dictionary
    ///   (with `kCGSSessionOnConsoleKey` present) represents `screenIsLocked: false`.
    public static func fromCGSessionDictionary(_ dict: [String: Any]?) -> OPDSessionLockSnapshot {
        guard let dict else { return .unknown }

        let onConsole: Bool
        if let b = dict["kCGSSessionOnConsoleKey"] as? Bool {
            onConsole = b
        } else if let i = dict["kCGSSessionOnConsoleKey"] as? Int {
            onConsole = (i != 0)
        } else {
            return .unknown
        }

        let screenIsLocked: Bool
        if let rawLocked = dict["CGSSessionScreenIsLocked"] {
            if let b = rawLocked as? Bool {
                screenIsLocked = b
            } else if let i = rawLocked as? Int {
                screenIsLocked = (i != 0)
            } else {
                return .unknown
            }
        } else {
            if let rawLoginDone = dict["kCGSessionLoginDoneKey"] {
                if let b = rawLoginDone as? Bool {
                    if !b { return .unknown }
                } else if let i = rawLoginDone as? Int {
                    if i == 0 { return .unknown }
                } else {
                    return .unknown
                }
            }
            screenIsLocked = false
        }

        return .valid(onConsole: onConsole, screenIsLocked: screenIsLocked)
    }
}

