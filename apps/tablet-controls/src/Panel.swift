// SPDX-License-Identifier: BSD-2-Clause-Patent
// What one sees: large tiles, and a page of settings behind those with an arrow. Sizes are for a finger and for an arm's length.
// Liquid Glass, the system's own and nothing painted over it: each tile is a piece of glass over the desktop with no plate behind; a page is one sheet of glass with plain rows and the system's controls on it,
// because glass must not lie on glass. A tile's glass grows into its page. The system draws it whole only in a window that has the focus, see Quiet. Reduce Transparency and Increase Contrast are the system's business.
// Solid: one plate behind everything, only with the setting Look = solid, for a tablet whose graphics are too slow for glass.
import SwiftUI

/// The line at the top. It has its own model, so that a new reading each second draws only that line and not the tiles.
struct Top: Equatable {
    var percent: Int?, watts: Double?, degrees: Int?            // as they are shown, so that the same words are not drawn again
    init(_ r: Reading) {
        percent = (r.power.map { Int($0.percent) } ?? r.charge.map { $0.state.percent }).flatMap { $0 >= 0 ? $0 : nil }
        watts = r.power.map { ($0.watts * 10).rounded() / 10 }
        degrees = r.degrees.map { Int($0.rounded()) }
    }
}
final class Status: ObservableObject { @Published var now = Top(Reading()) }

final class Model: ObservableObject {
    enum Page: Hashable { case tiles, keyboard, pin, charge, rays, plugins, addon(String), more }
    @Published var now = Reading()
    @Published var page = Page.tiles
    @Published var glass = false
    var moves = true                            // does a tile grow into its page? not with Reduce Motion
    let status = Status()
    /// A new reading. What did not change is not drawn again.
    func take(_ new: Reading) {
        let top = Top(new)
        if top != status.now { status.now = top }
        var rest = new
        rest.power = nil; rest.degrees = nil
        if rest != now { now = rest }
    }
    var ask: (Wish) -> Void = { _ in }
    func wish(_ wish: Wish) {
        now.expect(wish)
        ask(wish)
    }
}

/// What one page shows. Only the page that is seen is told of a new reading.
final class Face: ObservableObject {
    let page: Model.Page
    @Published var now: Reading
    init(_ page: Model.Page, _ now: Reading) { self.page = page; self.now = now }
}
/// The pages behind the arrows that are there with this reading.
func pages(_ r: Reading) -> [Model.Page] {
    tiles(r).compactMap { switch $0 { case .keyboard: .keyboard; case .charge: .charge; case .lock: .pin; case .rays: .rays; default: nil } } + [.plugins] + r.addons.map { .addon($0.id) } + [.more]
}

enum Look {
    static let width: CGFloat = 580, gap: CGFloat = 12, tile: CGFloat = 88, row: CGFloat = 60, radius: CGFloat = 22, sheet: CGFloat = 34
    static let title = Font.system(size: 19, weight: .semibold), line = Font.system(size: 15), number = Font.system(size: 34, weight: .semibold, design: .rounded)
    static let fill = Color.primary.opacity(0.075)
    /// The colours of the round symbols of what is on, dark enough for a white symbol. Plain numbers: glass lets the system's own .green and .orange glow until the symbol is lost.
    static let red = Color(red: 0.90, green: 0.22, blue: 0.21), green = Color(red: 0.13, green: 0.62, blue: 0.27), orange = Color(red: 0.88, green: 0.45, blue: 0.0), purple = Color(red: 0.62, green: 0.29, blue: 0.85)
    static let merge: CGFloat = 8               // pieces of glass nearer than this flow together; less than the gap, so at rest each stands alone
    static let change = 0.3                     // seconds from a tile to its page
}
extension EnvironmentValues {
    @Entry var glassy = false                   // do pieces have glass of their own? not on a page: the page is the glass
    @Entry var placed: (Model.Page, CGRect) -> Void = { _, _ in }       // told where a tile with a page is
    @Entry var pressing: (Bool) -> Void = { _ in }                       // told when a finger comes down on the glass and leaves it
}
/// The ground of one piece: glass that answers to a finger, darker or lighter and a little larger (macOS 27 does nothing by itself for SwiftUI's .interactive(), only for AppKit's glass), or a light fill on whatever is behind. page: the page this piece opens.
struct Plate<S: Shape>: ViewModifier {
    @Environment(\.glassy) private var glassy
    @Environment(\.placed) private var placed
    @Environment(\.colorScheme) private var scheme
    @State private var pressed = false
    let shape: S
    var fill = Look.fill, touch = true, page: Model.Page?
    func body(content: Content) -> some View {
        if !glassy { content.background(shape.fill(fill)) }
        else { content.environment(\.pressing) { if touch { pressed = $0 } }.glassEffect(.regular.tint(pressed ? (scheme == .dark ? Color.white.opacity(0.18) : .black.opacity(0.12)) : nil), in: shape)
            .scaleEffect(pressed ? 1.02 : 1).animation(.spring(duration: 0.25, bounce: 0.3), value: pressed).onGeometryChange(for: CGRect.self) { $0.frame(in: .named("room")) } action: { new in page.map { placed($0, new) } } }
    }
}
extension View {
    func second() -> some View { foregroundStyle(.primary.opacity(0.92)) }     // the look of the smaller words; the system's .secondary is too faint on glass over a busy desktop
    func plate(_ page: Model.Page? = nil) -> some View { modifier(Plate(shape: RoundedRectangle(cornerRadius: Look.radius, style: .continuous), page: page)) }
}
/// Glass answers by itself; what lies on a page grows a little fainter under the finger.
struct Press: ButtonStyle {
    @Environment(\.glassy) private var glassy
    @Environment(\.pressing) private var pressing
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.contentShape(Rectangle()).opacity(configuration.isPressed && !glassy ? 0.55 : 1).onChange(of: configuration.isPressed) { pressing($1) }
    }
}

// MARK: - the pieces

struct Round: View {
    let symbol: String
    var on = false, tint = Color.accentColor, size: CGFloat = 54
    var body: some View {
        Image(systemName: symbol).font(.system(size: size * 0.42, weight: .medium)).foregroundStyle(on ? Color.white : Color.primary)
            .frame(width: size, height: size).background(Circle().fill(on ? tint : Color.primary.opacity(0.10)))
    }
}
/// The round buttons at the top.
struct Dot: View {
    let symbol: String, label: String
    var page: Model.Page?
    let tap: () -> Void
    var body: some View {
        Button(action: tap) { Image(systemName: symbol).font(.system(size: 20, weight: .medium)).frame(width: 48, height: 48) }.buttonStyle(Press())
            .modifier(Plate(shape: Circle(), fill: Color.primary.opacity(0.10), page: page)).accessibilityLabel(label)
    }
}
/// A tile: a tap does it, the arrow at its end opens its page.
struct Wide: View {
    let title: String, line: String, symbol: String
    var on = false, tint = Color.accentColor, page: Model.Page?
    var more: (() -> Void)?
    let tap: () -> Void
    var body: some View {
        HStack(spacing: 0) {
            Button(action: tap) {
                HStack(spacing: 13) {
                    Round(symbol: symbol, on: on, tint: tint)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(title).font(Look.title).lineLimit(1).minimumScaleFactor(0.8)
                        Text(line).font(Look.line).second().lineLimit(2).minimumScaleFactor(0.85).multilineTextAlignment(.leading)
                    }
                    Spacer(minLength: 0)
                }.padding(.leading, 14).frame(maxHeight: .infinity)
            }.buttonStyle(Press()).accessibilityLabel("\(title), \(line)").accessibilityAddTraits(on ? .isSelected : [])
            if let more {
                Button(action: more) {
                    Image(systemName: "chevron.right").font(.system(size: 17, weight: .bold)).second().frame(width: 50).frame(maxHeight: .infinity)
                }.buttonStyle(Press()).accessibilityLabel("Settings of \(title)")
            } else { Color.clear.frame(width: 10) }
        }.frame(height: Look.tile).plate(page)
    }
}
struct Half: View {
    let title: String, symbol: String, tap: () -> Void
    var body: some View {
        Button(action: tap) {
            VStack(spacing: 7) {
                Image(systemName: symbol).font(.system(size: 25, weight: .medium))
                Text(title).font(.system(size: 16, weight: .semibold))
            }.frame(maxWidth: .infinity).frame(height: Look.tile)
        }.buttonStyle(Press()).plate()
    }
}
/// The system's switch; the whole row is there for the finger.
struct Switch: View {
    let title: String, on: Bool, tap: (Bool) -> Void
    var body: some View {
        HStack {
            Text(title).font(.system(size: 17)).multilineTextAlignment(.leading)
            Spacer(minLength: 12)
            Knob(on: on, tap: tap)
        }.padding(.horizontal, 16).frame(minHeight: Look.row).contentShape(Rectangle()).onTapGesture { tap(!on) }
            .accessibilityRepresentation { Toggle(title, isOn: Binding { on } set: { tap($0) }) }
    }
}
struct Knob: View {
    let on: Bool, tap: (Bool) -> Void
    var body: some View { Toggle("", isOn: Binding { on } set: { tap($0) }).toggleStyle(.switch).labelsHidden().controlSize(.large).tint(.green) }
}
/// One plugin in the list: what it is and how it is; a tap opens its page, the switch switches it.
struct PluginRow: View {
    let plugin: AddOn, open: () -> Void, tap: (Bool) -> Void
    private var words: String {
        if !plugin.on || !plugin.running || plugin.permissions.isEmpty { return plugin.state }
        if !plugin.missing.isEmpty { return "Not allowed: " + plugin.missing.joined(separator: ", ") }
        return plugin.state + (plugin.permissions.allSatisfy { $0.given == true } ? ", has its permissions" : ", permissions not known")
    }
    var body: some View {
        let wrong = plugin.on && (!plugin.running || !plugin.missing.isEmpty)
        HStack(spacing: 0) {
            Button(action: open) {
                HStack(spacing: 13) {
                    Round(symbol: plugin.symbol, on: plugin.on)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(plugin.title).font(Look.title).lineLimit(1)
                        Text(plugin.line).font(Look.line).second().lineLimit(3).multilineTextAlignment(.leading).fixedSize(horizontal: false, vertical: true)
                        Label(words, systemImage: wrong ? "exclamationmark.triangle.fill" : plugin.on ? "checkmark.circle.fill" : "circle").font(Look.line.weight(.semibold)).padding(.top, 2)
                    }
                    Spacer(minLength: 8)
                }.padding(.leading, 14).padding(.vertical, 14)
            }.buttonStyle(Press()).accessibilityLabel("\(plugin.title), \(plugin.state), \(plugin.line)")
            Knob(on: plugin.on, tap: tap).padding(.horizontal, 6).frame(maxHeight: .infinity).contentShape(Rectangle()).onTapGesture { tap(!plugin.on) }.accessibilityLabel("\(plugin.title) on")
            Button(action: open) { Image(systemName: "chevron.right").font(.system(size: 17, weight: .bold)).second().frame(width: 44).frame(maxHeight: .infinity) }.buttonStyle(Press()).accessibilityLabel("Settings of \(plugin.title)")
        }.fixedSize(horizontal: false, vertical: true)
    }
}
struct PermissionRow: View {
    let permission: AddOn.Permission, tap: () -> Void
    var body: some View {
        Button(action: tap) {
            HStack(spacing: 10) {
                Text(permission.name).font(.system(size: 17))
                Spacer(minLength: 12)
                Text(permission.given == true ? "Allowed" : permission.given == false ? "Not allowed. Tap to allow it" : "Not known. Tap to look").font(Look.line).second()
                Image(systemName: permission.given == true ? "checkmark.circle.fill" : permission.given == false ? "exclamationmark.triangle.fill" : "questionmark.circle").font(.system(size: 17))
            }.padding(.horizontal, 16).frame(minHeight: Look.row)
        }.buttonStyle(Press()).accessibilityElement(children: .combine)
    }
}
/// Asks once more, for a few seconds.
struct RemoveButton: View {
    let tap: () -> Void
    @State private var sure = false
    var body: some View {
        Big(title: sure ? "Tap again to remove it" : "Remove", symbol: "trash") {
            if sure { sure = false; tap() } else { sure = true; DispatchQueue.main.asyncAfter(deadline: .now() + 4) { sure = false } }
        }
    }
}
struct Choice: View {
    let names: [String], chosen: Int?, tap: (Int) -> Void
    var body: some View {
        HStack(spacing: 8) {
            ForEach(Array(names.enumerated()), id: \.offset) { i, name in
                Button { tap(i) } label: {
                    Text(name).font(.system(size: 17, weight: .medium)).lineLimit(1).minimumScaleFactor(0.7).foregroundStyle(i == chosen ? Color.white : Color.primary)
                        .frame(maxWidth: .infinity).frame(height: 50).background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(i == chosen ? Color.accentColor : Look.fill))
                }.buttonStyle(Press()).accessibilityAddTraits(i == chosen ? .isSelected : [])
            }
        }
    }
}
/// A number: the system's slider. It is written when the finger lets go.
struct Steps: View {
    let setting: AddOn.Setting, value: Double, tap: (Double) -> Void
    @State private var moving: Double?
    var body: some View {
        HStack(spacing: 14) {
            Text(setting.title).font(.system(size: 17))
            Spacer(minLength: 12)
            Slider(value: Binding { moving ?? value } set: { moving = ($0 * 100).rounded() / 100 }, in: setting.least...setting.most) { began in if !began, let now = moving { tap(now); moving = nil } }
                .controlSize(.extraLarge).labelsHidden().frame(width: 230).accessibilityLabel(setting.title)
            Text(String(format: "%.1f", moving ?? value)).font(.system(size: 18, weight: .semibold).monospacedDigit()).frame(width: 38, alignment: .trailing)
        }.padding(.horizontal, 16).frame(minHeight: Look.row)
    }
}
struct Group2<Content: View>: View {            // rows on one ground
    @ViewBuilder let content: Content
    var body: some View { VStack(spacing: 0) { content }.background(RoundedRectangle(cornerRadius: Look.radius, style: .continuous).fill(Look.fill)) }
}
struct Hint: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View { Text(text).font(Look.line).second().fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6).frame(maxWidth: .infinity, alignment: .leading) }
}
struct Big: View {
    let title: String, symbol: String
    var strong = false
    let tap: () -> Void
    var body: some View {
        Button(action: tap) {
            Label(title, systemImage: symbol).font(.system(size: 17, weight: .semibold)).foregroundStyle(strong ? Color.white : Color.primary).frame(maxWidth: .infinity).frame(height: 54)
                .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(strong ? Color.accentColor : Look.fill))
        }.buttonStyle(Press())
    }
}

// MARK: - the pages

struct TopLine: View {
    @ObservedObject var status: Status
    let more: () -> Void, close: () -> Void
    @Environment(\.glassy) private var glassy
    var body: some View {
        HStack(spacing: 10) {
            HStack(spacing: 10) {
                if let percent = status.now.percent {
                    Text("\(percent) %").font(Look.number)
                    VStack(alignment: .leading, spacing: 1) {
                        if let watts = status.now.watts { Text(String(format: "The tablet uses %.1f W", watts)) }
                        if let degrees = status.now.degrees { Text("Battery \(degrees) °C") }
                    }.font(Look.line).second()
                } else { Text("Tablet Controls").font(.system(size: 24, weight: .semibold)) }
            }.padding(.horizontal, glassy ? 18 : 0).frame(height: 52).modifier(Plate(shape: Capsule(), fill: .clear, touch: false))
            Spacer()
            Dot(symbol: "ellipsis", label: "More", page: .more, tap: more)
            Dot(symbol: "xmark", label: "Close", tap: close)
        }.padding(.horizontal, glassy ? 0 : 6).frame(height: 52)
    }
}
struct Trouble: View {
    let text: String
    @Environment(\.glassy) private var glassy
    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.red)
            Text(text).foregroundStyle(glassy ? Color.primary : .red)
        }.font(.system(size: 15, weight: .semibold)).frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, glassy ? 18 : 6).padding(.vertical, glassy ? 14 : 0)
            .modifier(Plate(shape: RoundedRectangle(cornerRadius: Look.radius, style: .continuous), fill: .clear, touch: false)).accessibilityElement(children: .combine)
    }
}
struct Card: View {
    let model: Model, page: Model.Page, now: Reading
    var body: some View {
        VStack(spacing: Look.gap) {
            switch page {
            case .tiles:
                TopLine(status: model.status, more: { model.page = .more }, close: { model.wish(.close) })
                ForEach(rows(tiles(now)), id: \.self) { row in HStack(spacing: Look.gap) { ForEach(row, id: \.self) { tile($0) } } }
            case .keyboard: header("Keyboard"); keyboard
            case .pin: header("PIN"); pin
            case .charge: header("Charging"); charge
            case .rays: header("Ray tracing"); rays
            case .plugins: header("Plugins"); plugins
            case .addon(let id): header(now.addons.first { $0.id == id }?.title ?? "", back: .plugins); addon(id)
            case .more: header("More"); more
            }
            if !now.note.isEmpty { Trouble(text: now.note) }
        }.padding(16)
    }

    private func header(_ title: String, back: Model.Page = .tiles) -> some View {
        HStack(spacing: 12) {
            Dot(symbol: "chevron.left", label: "Back") { model.page = back }
            Text(title).font(.system(size: 24, weight: .semibold))
            Spacer()
            Dot(symbol: "xmark", label: "Close") { model.wish(.close) }
        }.padding(.horizontal, 6).frame(height: 52)
    }

    @ViewBuilder private func tile(_ tile: Tile) -> some View {
        switch tile {
        case .rotation:
            let locked = now.rotation?.locked == true
            Wide(title: "Rotation", line: locked ? "Locked" : "Turns with the tablet", symbol: locked ? "lock.rotation" : "lock.rotation.open", on: locked, tint: Look.red) { model.wish(.rotationLock(!locked)) }
        case .turn:
            HStack(spacing: Look.gap) {
                Half(title: "Turn left", symbol: "rotate.left") { model.wish(.turn(270)) }
                Half(title: "Turn right", symbol: "rotate.right") { model.wish(.turn(90)) }
            }
        case .keyboard:
            let k = now.keyboard ?? .init()
            Wide(title: "Keyboard", line: !k.running ? "Off. Tap to start it" : k.shown ? "Tap to hide it" : "Tap to show it", symbol: "keyboard", on: k.shown, page: .keyboard,
                 more: { model.page = .keyboard }) { model.wish(!k.running ? .keyboardRunning(true) : .keyboardShown(!k.shown)) }
        case .automatic:
            let k = now.keyboard ?? .init()
            Wide(title: "Automatic", line: k.automatic ? "Keyboard comes in text fields" : "Keyboard only by hand", symbol: "hand.tap", on: k.automatic && k.running) {
                if k.running { model.wish(.keyboardSet(.automatic(!k.automatic))) } }
        case .charge:
            let c = now.charge?.state
            Wide(title: "Charging", line: c?.line ?? "", symbol: c?.resting == true ? "powerplug.fill" : "powerplug", on: c.map { $0.limit > 0 || $0.passthrough } ?? false, tint: Look.green, page: .charge,
                 more: { model.page = .charge }) { model.page = .charge }
        case .full:
            let left = now.full ?? 0
            Wide(title: "Full speed", line: left > 0 ? "Still \(clock(left))" : now.curve == 0 ? "Always on" : "Tap for two minutes", symbol: "speedometer", on: left > 0, tint: Look.orange) {
                model.wish(.full(left > 0 ? 0 : 120)) }
        case .lock:
            let on = now.pin?.on == true
            Wide(title: on ? "Lock now" : "PIN", line: on ? "Opens with your PIN" : now.pin?.rescued == true ? "Was switched off for safety" : "Off. Tap to set one", symbol: "lock.fill", page: .pin, more: { model.page = .pin }) {
                model.wish(on ? .lockNow : .pinWindow) }
        case .cover:
            let on = now.cover == true
            Wide(title: "Cover", line: on ? "Sleeps when closed" : "Off", symbol: on ? "book.closed.fill" : "book.closed", on: on) { model.wish(.cover(!on)) }
        case .rays:
            let count = now.rays?.apps.filter(\.on).count ?? 0
            Wide(title: "Ray tracing", line: count == 0 ? "Off" : count == 1 ? "On for one app" : "On for \(count) apps", symbol: "rays", on: count > 0, tint: Look.purple, page: .rays, more: { model.page = .rays }) { model.page = .rays }
        case .plugins: Wide(title: "Plugins", line: pluginsLine(now.addons), symbol: "puzzlepiece.extension", page: .plugins, more: { model.page = .plugins }) { model.page = .plugins }
        case .addon(let id):
            if let a = now.addons.first(where: { $0.id == id }) {
                Wide(title: a.title, line: a.state, symbol: a.symbol, on: a.on, page: .addon(id), more: { model.page = .addon(id) }) { model.wish(.addon(id, on: !a.on)) }
            }
        }
    }

    @ViewBuilder private var keyboard: some View {
        if let k = now.keyboard {
            if k.running {
                Choice(names: ["Docked", "Floating", "Split"], chosen: k.mode) { model.wish(.keyboardSet(.mode($0))) }
                Choice(names: ["Comfortable", "Pro, with arrow keys"], chosen: k.layout) { model.wish(.keyboardSet(.layout($0))) }
                Group2 {
                    Switch(title: "Show it when a text field is tapped", on: k.automatic) { model.wish(.keyboardSet(.automatic($0))) }
                    Switch(title: "Stay away while a keyboard is connected", on: k.stayAway) { model.wish(.keyboardSet(.stayAway($0))) }
                    Switch(title: "Handle at the edge of the screen", on: k.handle) { model.wish(.keyboardSet(.handle($0))) }
                    Switch(title: "Word suggestions", on: k.words) { model.wish(.keyboardSet(.words($0))) }
                    Switch(title: "Key clicks", on: k.clicks) { model.wish(.keyboardSet(.clicks($0))) }
                }
                HStack(spacing: Look.gap) {
                    Big(title: "Quit until the next login", symbol: "power") { model.wish(.keyboardRunning(false)) }
                    Big(title: "Restart", symbol: "arrow.clockwise") { model.wish(.keyboardRestart) }
                }
                Big(title: "It types nothing? Allow it…", symbol: "hand.raised") { model.wish(.keyboardAllow) }
            } else {
                Big(title: "Start the keyboard", symbol: "power", strong: true) { model.wish(.keyboardRunning(true)) }
            }
        }
    }
    @ViewBuilder private var pin: some View {
        if let p = now.pin {
            if p.on {
                Big(title: "Lock now", symbol: "lock.fill", strong: true) { model.wish(.lockNow) }
                Group2 { Switch(title: "Ask for the PIN after sleep", on: p.lockOnSleep) { model.wish(.lockOnSleep($0)) } }
            }
            Big(title: p.on ? "Change the PIN…" : "Set a PIN…", symbol: "key.fill", strong: !p.on) { model.wish(.pinWindow) }
            Hint("Your password always works on the lock screen too.")
        }
    }
    @ViewBuilder private var charge: some View {
        if let c = now.charge {
            Text(c.trouble.isEmpty ? c.state.line : "Not switched: " + c.trouble).font(Look.title).foregroundStyle(c.trouble.isEmpty ? Color.primary : .red).padding(.horizontal, 6).frame(maxWidth: .infinity, alignment: .leading)
            let limits = Set([0, 80, 90, c.state.own]).sorted()
            Choice(names: limits.map { $0 == 0 ? "No limit" : "Stop at \($0) %" }, chosen: limits.firstIndex(of: c.state.own)) { model.wish(.limit(limits[$0])) }
            if c.state.system > 0 { Hint("System Settings has a limit too: \(c.state.system) %. The lower one counts.") }
            Group2 { Switch(title: "Passthrough", on: c.state.passthrough) { model.wish(.passthrough($0)) } }
            Hint("Passthrough: the battery rests and the charger feeds the tablet. It begins above 20 %.")
        }
    }
    @ViewBuilder private var rays: some View {
        if let r = now.rays {
            Hint("Better light and shadows in games that can do it. It is slower. A change counts when the app is started again.")
            if r.apps.isEmpty { Hint("No other apps found.") }
            Group2 { ForEach(r.apps) { app in Switch(title: app.name, on: app.on) { model.wish(.rays(app.id, $0)) } } }
        }
    }
    @ViewBuilder private var plugins: some View {
        if now.addons.isEmpty { Hint("No plugins are installed. A plugin comes as a package of its own and is installed by its own script.") } else {
            Group2 { ForEach(now.addons) { a in PluginRow(plugin: a, open: { model.page = .addon(a.id) }) { model.wish(.addon(a.id, on: $0)) } } }
            Hint("Each is a program of its own. Switched off, it does not run and does not start at login.")
        }
    }
    @ViewBuilder private func addon(_ id: String) -> some View {
        if let a = now.addons.first(where: { $0.id == id }) {
            Hint(a.line)
            Group2 {
                Switch(title: "On", on: a.on) { model.wish(.addon(id, on: $0)) }
                Switch(title: "Show as a tile on the main page", on: a.tile) { model.wish(.addonTile(id, $0)) }
            }
            if a.on, !a.running { Hint("Its program does not run.") }
            if !a.permissions.isEmpty { Group2 { ForEach(a.permissions, id: \.name) { p in PermissionRow(permission: p) { model.wish(.addonAllow(p.name)) } } } }
            if !a.settings.isEmpty { Group2 {
                ForEach(a.settings, id: \.key) { s in
                    switch s.value {
                    case .yes(let on): Switch(title: s.title, on: on) { model.wish(.addonSet(id, key: s.key, .yes($0))) }
                    case .number(let n): Steps(setting: s, value: n) { model.wish(.addonSet(id, key: s.key, .number($0))) }
                    }
                }
            } }
            RemoveButton { model.wish(.addonRemove(id)); model.page = .plugins }
        }
    }
    @ViewBuilder private var more: some View {
        Hint("Handle at the right edge that opens this panel. When needed: in full screen, and upright, where the menu bar has no room for the icon.")
        Choice(names: ["When needed", "Always", "Never"], chosen: now.handle.rawValue) { model.wish(.handle(HandleMode(rawValue: $0) ?? .automatic)) }
        Hint("Opening the app Tablet Controls shows this panel too.")
        Big(title: now.addons.isEmpty ? "Plugins" : "Plugins (\(now.addons.count))", symbol: "puzzlepiece.extension") { model.page = .plugins }
        if let curve = now.curve { Hint(curve == 0 ? "Graphics: always at full speed." : "Graphics: slower at rest to save power, at full speed when there is work.") }
        Hint(now.version)
    }
}

/// One page in the room for the card, at its top; it scrolls when it is higher. Deck puts it on the screen.
struct Leaf: View {
    enum Ground { case tiles, sheet, solid(AnyView) }       // tiles: each its own glass; sheet: on the one glass Deck lays under it; solid: on that plate
    let model: Model
    @ObservedObject var face: Face
    let ground: Ground
    var placed: (Model.Page, CGRect) -> Void = { _, _ in }, high: (CGFloat) -> Void = { _ in }
    var body: some View {
        ZStack(alignment: .top) {
            if case .sheet = ground {} else { Color.clear.contentShape(Rectangle()).onTapGesture { model.wish(.close) } }       // below the card
            grounded.onGeometryChange(for: CGFloat.self) { $0.size.height } action: { high($0) }
        }.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top).coordinateSpace(.named("room"))
    }
    private var sheet: RoundedRectangle { RoundedRectangle(cornerRadius: Look.sheet, style: .continuous) }
    @ViewBuilder private var grounded: some View {
        switch ground {
        case .tiles: GlassEffectContainer(spacing: Look.merge) { fitting.environment(\.glassy, true).environment(\.placed, placed) }.contentShape(sheet).onTapGesture {}       // all tiles' glass drawn in one go
        case .sheet: fitting
        case .solid(let plate): fitting.background(plate).clipShape(sheet).overlay(sheet.strokeBorder(Color.primary.opacity(0.14), lineWidth: 1)).contentShape(sheet).onTapGesture {}
        }
    }
    private var fitting: some View {
        ViewThatFits(in: .vertical) {
            Card(model: model, page: face.page, now: face.now)
            ScrollView(.vertical) { Card(model: model, page: face.page, now: face.now) }
        }
    }
}
