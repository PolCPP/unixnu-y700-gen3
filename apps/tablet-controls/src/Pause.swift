// SPDX-License-Identifier: BSD-2-Clause-Patent
// Waiting in an async function. Swift's own sleep takes the chip's clock for one of 24 MHz; the tablet's ticks at 19.2 MHz, so there it ends late by a quarter
// of the time since the start. Dispatch's timers ask the kernel for the speed and are right. test/scripts.sh sees to it that Swift's sleep stays out.
import Foundation

/// Returns after so many seconds, or at once when its task is cancelled.
func pause(_ seconds: Double) async {
    let once = Once()
    await withTaskCancellationHandler {
        await withCheckedContinuation { (rest: CheckedContinuation<Void, Never>) in
            once.wait(rest)
            DispatchQueue.global(qos: .userInitiated).asyncAfter(deadline: .now() + seconds) { once.go() }
        }
    } onCancel: { once.go() }
}
/// Lets the waiting one go exactly once, whoever comes first: the timer, the cancellation, or a cancellation before the waiting began.
private final class Once: @unchecked Sendable {
    private let lock = NSLock()
    private var rest: CheckedContinuation<Void, Never>?, gone = false
    func wait(_ new: CheckedContinuation<Void, Never>) { lock.withLock { rest = new }; if lock.withLock({ gone }) { go() } }
    func go() { lock.withLock { () -> CheckedContinuation<Void, Never>? in gone = true; defer { rest = nil }; return rest }?.resume() }
}
