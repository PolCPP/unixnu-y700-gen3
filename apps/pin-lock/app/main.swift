// SPDX-License-Identifier: BSD-2-Clause-Patent
// PIN Lock: the window where the PIN for the lock screen is set, and (--agent) the part that locks the tablet when it goes to sleep.
// Talks to the root helper opd-unlockd, which checks the Mac password itself; nothing typed here is kept.
import SwiftUI
import IOKit.pwr_mgt

let agentLabel = "local.pinlock.agent", settings = UserDefaults(suiteName: "local.pinlock.settings")!
var lockOnSleep: Bool {
    get { settings.object(forKey: "LockOnSleep") as? Bool ?? true }
    set { settings.set(newValue, forKey: "LockOnSleep") }
}

/// One question to the helper; nil when it does not answer.
func ask(_ question: [String: Any]) -> [String: Any]? {
    let s = socket(AF_UNIX, SOCK_STREAM, 0)
    guard s >= 0 else { return nil }
    defer { close(s) }
    var on: Int32 = 1, wait = timeval(tv_sec: 10, tv_usec: 0)
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, 4)
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, socklen_t(MemoryLayout<timeval>.size))
    var a = sockaddr_un()
    a.sun_family = sa_family_t(AF_UNIX)
    withUnsafeMutableBytes(of: &a.sun_path) { $0.copyBytes(from: Array("/var/run/org.unixnu.opdunlock.sock".utf8)) }
    let there = withUnsafePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(s, $0, socklen_t(MemoryLayout<sockaddr_un>.size)) } }
    guard there == 0, var line = try? JSONSerialization.data(withJSONObject: question, options: .withoutEscapingSlashes) else { return nil }
    line.append(10)
    guard line.withUnsafeBytes({ write(s, $0.baseAddress, $0.count) }) == line.count else { return nil }
    var all = Data(), part = [UInt8](repeating: 0, count: 4096)
    while !all.contains(10), all.count < 65536 {
        let n = read(s, &part, part.count)
        if n <= 0 { break }
        all.append(contentsOf: part[0..<n])
    }
    return (try? JSONSerialization.jsonObject(with: all)) as? [String: Any]
}

/// nil: all right.
func pinProblem(_ pin: String, _ again: String) -> String? {
    if !(4...8).contains(pin.count) || !pin.allSatisfy({ $0.isASCII && $0.isNumber }) { return "The PIN needs 4 to 8 digits." }
    if Set(pin).count == 1 || "01234567890".contains(pin) || "09876543210".contains(pin) { return "That PIN is too easy to guess." }
    return pin == again ? nil : "The two PINs are not the same."
}
func said(_ answer: [String: Any]?) -> String? {
    guard let answer else { return "The lock service does not answer." }
    if answer["ok"] as? Bool == true { return nil }
    switch answer["error"] as? String {
    case "invalid_macos_password": return "That is not your Mac password."
    case let e?: return "Did not work: \(e) \(answer["detail"] as? String ?? "")"
    default: return "Did not work."
    }
}

/// Is this person's desktop on the screen and open?
func onScreen() -> Bool {
    let s = CGSessionCopyCurrentDictionary() as? [String: Any]
    return s?["kCGSSessionOnConsoleKey"] as? Bool == true && s?["CGSSessionScreenIsLocked"] as? Bool != true
}

/// Locks this desktop like Control-Command-Q does; the PIN screen comes over it. One request at a time.
@discardableResult func lockNow() -> Bool {
    guard onScreen(), ask(["cmd": "status"])?["authdbEnabled"] as? Bool == true,
          let h = dlopen("/System/Library/PrivateFrameworks/login.framework/Versions/A/login", RTLD_LAZY), let f = dlsym(h, "SACLockScreenImmediate"),
          ask(["cmd": "claim_lock"])?["ok"] as? Bool == true else { return false }
    unsafeBitCast(f, to: (@convention(c) () -> Int32).self)()
    return true
}

// MARK: - the agent

final class Agent {
    var root: io_connect_t = 0, port: IONotificationPortRef?, notifier: io_object_t = 0
    let queue = DispatchQueue(label: "local.pinlock.agent")
    func note(_ text: String) { print(Date().formatted(.iso8601), text); fflush(stdout) }
    func run() -> Never {
        let me = Unmanaged.passUnretained(self).toOpaque()
        root = IORegisterForSystemPower(me, &port, { me, _, kind, argument in
            Unmanaged<Agent>.fromOpaque(me!).takeUnretainedValue().power(kind, Int(bitPattern: argument))
        }, &notifier)
        guard root != 0, let port else { note("no power messages"); exit(1) }
        IONotificationPortSetDispatchQueue(port, queue)
        note("ready, lock on sleep \(lockOnSleep)")
        dispatchMain()
    }
    func power(_ kind: UInt32, _ argument: Int) {
        switch kind {
        case 0xe0000270: IOAllowPowerChange(root, argument)       // can the system sleep?
        case 0xe0000280:                                          // it will sleep: lock first, but never hold it for long
            if lockOnSleep, lockNow() {
                let start = DispatchTime.now().uptimeNanoseconds
                var waited = 0
                while onScreen(), waited < 90 { usleep(100_000); waited += 1 }
                if !onScreen() { usleep(600_000) }
                note("going to sleep, locked \(!onScreen()) after \((DispatchTime.now().uptimeNanoseconds - start) / 1_000_000) ms")
            }
            IOAllowPowerChange(root, argument)
        case 0xe0000300:                                          // awake
            if lockOnSleep, onScreen(), lockNow() { note("awake and not locked: locked now") }
        default: break
        }
    }
}

// MARK: - the window

struct PinField: View {
    let title: String
    @Binding var text: String
    var body: some View {
        SecureField(title, text: $text).textFieldStyle(.roundedBorder).controlSize(.large).font(.title3)
    }
}

struct Main: View {
    @State private var on = false
    @State private var there = true
    @State private var atStart = false
    @State private var atSleep = lockOnSleep
    @State private var rescued = false
    @State private var password = ""
    @State private var pin = ""
    @State private var again = ""
    @State private var message = ""
    @State private var bad = false
    @State private var busy = false
    @State private var setting = false
    @State private var locking = false
    func refresh() {
        let s = ask(["cmd": "status"])
        there = s != nil
        on = s?["authdbEnabled"] as? Bool ?? false
        atStart = on && s?["autoLoginEnabled"] as? Bool == false
        rescued = s?["rescued"] as? Bool ?? false
    }
    func tell(_ problem: String?, _ good: String) { message = problem ?? good; bad = problem != nil }
    func work(_ steps: @escaping () -> String?, _ good: String, then: @escaping (Bool) -> Void = { _ in }) {
        busy = true
        DispatchQueue.global().async {
            let problem = steps()
            DispatchQueue.main.async { busy = false; tell(problem, good); then(problem == nil); refresh() }
        }
    }
    func save() {
        if let p = pinProblem(pin, again) { return tell(p, "") }
        let word = password, code = pin, start = atStart
        work({
            if let p = said(ask(["cmd": "setup_pin", "username": NSUserName(), "password": word, "secret": code])) { return p }
            return said(ask(["cmd": "enable_authdb", "username": NSUserName(), "password": word, "atStart": start]))
        }, "Your PIN is set.") { ok in
            password = ""
            if ok { pin = ""; again = ""; setting = false }
        }
    }
    func change(start: Bool) {
        let word = password
        work({ said(ask(["cmd": "enable_authdb", "username": NSUserName(), "password": word, "atStart": start])) },
             start ? "The tablet asks for the PIN when it starts." : "The tablet starts without asking.") { _ in password = "" }
    }
    func off() {
        let word = password
        work({ said(ask(["cmd": "disable_authdb", "username": NSUserName(), "password": word, "reenableAutoLogin": true])) },
             "The PIN screen is off.") { _ in password = "" }
    }
    func lock() {
        if locking { return }
        locking = true
        DispatchQueue.global().async {
            if !lockNow() { DispatchQueue.main.async { tell("Could not lock now.", "") } }
            DispatchQueue.main.asyncAfter(deadline: .now() + 3) { locking = false }
        }
    }
    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(spacing: 12) {
                Image(systemName: on ? "lock.fill" : "lock.open").font(.system(size: 30)).foregroundStyle(on ? .green : .secondary)
                VStack(alignment: .leading) {
                    Text(on ? "PIN is on" : "PIN is off").font(.title2.bold())
                    if !there { Text("The lock service is not running.").foregroundStyle(.red) }
                    if rescued { Text("The PIN screen did not come up, so the normal login was put back.").foregroundStyle(.orange) }
                }
                Spacer()
                if on { Button(locking ? "Locking…" : "Lock now", action: lock).disabled(locking) }
            }
            if !on || setting {
                PinField(title: "New PIN (6 or more digits is better)", text: $pin)
                PinField(title: "New PIN again", text: $again)
            }
            PinField(title: "Your Mac password", text: $password).onSubmit { if !on || setting { save() } }
            if on {
                Toggle("Ask for the PIN after sleep", isOn: $atSleep).onChange(of: atSleep) { lockOnSleep = atSleep }
            }
            HStack {
                if !on || setting {
                    Button("Set PIN", action: save).buttonStyle(.borderedProminent).disabled(password.isEmpty || pin.isEmpty)
                    if setting { Button("Cancel") { setting = false; pin = ""; again = "" } }
                } else {
                    Button("Change PIN") { setting = true; message = "" }
                    Button(atStart ? "Don't ask at start" : "Ask at start too") { change(start: !atStart) }.disabled(password.isEmpty)
                    Button("Turn off", role: .destructive, action: off).disabled(password.isEmpty)
                }
                if busy { ProgressView().controlSize(.small) }
            }.controlSize(.large)
            Text(message).foregroundStyle(bad ? .red : .green).frame(minHeight: 20)
            Text("Your password always works on the lock screen too. After 10 wrong PINs only the password works.").font(.callout).foregroundStyle(.secondary)
        }.padding(24).frame(width: 520).disabled(busy).onAppear(perform: refresh)
    }
}

struct Program: App {
    var body: some Scene { Window("PIN Lock", id: "main") { Main() }.windowResizability(.contentSize) }
}

if CommandLine.arguments.contains("--test") {
    precondition(pinProblem("482913", "482913") == nil && pinProblem("4829", "4829") == nil)
    precondition(pinProblem("482", "482") != nil && pinProblem("482913", "482914") != nil && pinProblem("48a913", "48a913") != nil)
    precondition(pinProblem("111111", "111111") != nil && pinProblem("123456", "123456") != nil && pinProblem("654321", "654321") != nil && pinProblem("٤٨٢٩١٣", "٤٨٢٩١٣") != nil)
    precondition(said(["ok": true]) == nil && said(nil) != nil && said(["ok": false, "error": "invalid_macos_password"]) == "That is not your Mac password.")
    print("pin lock: ok"); exit(0)
}
if CommandLine.arguments.contains("--status") { print(ask(["cmd": "status"]) ?? ["no": "answer"], "on screen", onScreen()); exit(0) }
if CommandLine.arguments.contains("--lock") { print(lockNow() ? "locked" : "not locked"); exit(0) }
if CommandLine.arguments.contains("--agent") { Agent().run() }
Program.main()
