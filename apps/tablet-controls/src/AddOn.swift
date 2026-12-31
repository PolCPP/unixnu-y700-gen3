// SPDX-License-Identifier: BSD-2-Clause-Patent
// A plugin is a folder in ~/Library/Application Support/Tablet Controls/Add-ons. In it: agent.plist, the launchd job of the plugin's own program, and tile.plist,
// what the panel shows for it: a title, a symbol, one sentence, the permissions it needs, and settings in the program's own preferences. The panel starts and stops that job
// and writes those settings. Nothing of a plugin is loaded into the panel, and the panel knows none by name. No folder, no word about it. The format: README.md, "Plugins".
import Foundation

struct AddOn: Equatable, Identifiable {
    enum Value: Equatable { case yes(Bool), number(Double) }
    struct Setting: Equatable {
        var key: String, title: String, value: Value
        var least = 0.0, most = 1.0, step = 0.1
    }
    var id: String                              // the folder's name
    var title: String, symbol: String, line: String
    var job: String                             // the label in agent.plist
    var domain: String
    var settings: [Setting]
    var permissions: [Permission] = []
    var log: String?                            // StandardOutPath in agent.plist
    var program: String?                        // the first of ProgramArguments
    var on = false, running = false, tile = false       // tile: also on the main page
    /// given: what the program itself wrote in its log when it started; nil: nothing.
    struct Permission: Equatable { var name: String, given: Bool? }
    /// What macOS calls its permissions, and where they are in System Settings.
    static let panes = ["Accessibility": "Privacy_Accessibility", "Input Monitoring": "Privacy_ListenEvent", "Screen Recording": "Privacy_ScreenCapture", "Full Disk Access": "Privacy_AllFiles",
                        "Camera": "Privacy_Camera", "Microphone": "Privacy_Microphone", "Bluetooth": "Privacy_Bluetooth", "Location": "Privacy_LocationServices", "Automation": "Privacy_Automation"]
    /// "<name> yes" or "<name> no", the last one counts.
    static func given(_ name: String, in log: String) -> Bool? {
        let yes = log.range(of: name + " yes", options: .backwards), no = log.range(of: name + " no", options: .backwards)
        guard let yes else { return no == nil ? nil : false }
        return no.map { $0.lowerBound < yes.lowerBound } ?? true
    }
    var missing: [String] { permissions.filter { $0.given == false }.map(\.name) }
    var state: String { !on ? "Off" : !running ? "Does not run" : missing.isEmpty ? "On" : "Needs a permission" }

    /// nil when a part is missing or makes no sense. `stored`: the program's own settings; what is not there has its usual value.
    init?(id: String, tile: [String: Any], agent: [String: Any], stored: (String, String) -> Any?) {
        func text(_ key: String, _ most: Int) -> String? { (tile[key] as? String).flatMap { (1...most).contains($0.count) ? $0 : nil } }
        guard let title = text("Title", 24), let symbol = text("Symbol", 60), let line = text("Line", 160), let domain = text("Domain", 100),
              let job = agent["Label"] as? String, !job.isEmpty, !job.contains("/"), !job.hasPrefix("com.apple."), !domain.hasPrefix("com.apple."), !domain.contains("/"), domain != "NSGlobalDomain" else { return nil }
        self.id = id; self.title = title; self.symbol = symbol; self.line = line; self.job = job; self.domain = domain
        program = (agent["ProgramArguments"] as? [String])?.first
        log = agent["StandardOutPath"] as? String
        if let names = tile["Permissions"] {
            guard let names = names as? [String], names.allSatisfy({ Self.panes[$0] != nil }) else { return nil }
            permissions = names.map { Permission(name: $0, given: nil) }
        }
        settings = []
        for one in (tile["Settings"] as? [[String: Any]] ?? []).prefix(12) {
            guard let key = one["Key"] as? String, let title = one["Title"] as? String, let usual = one["Usual"] as? NSNumber else { return nil }
            let now = stored(domain, key) as? NSNumber ?? usual
            if let least = one["Least"] as? Double, let most = one["Most"] as? Double, let step = one["Step"] as? Double {
                guard least < most, step > 0 else { return nil }
                settings.append(Setting(key: key, title: title, value: .number(min(max(now.doubleValue, least), most)), least: least, most: most, step: step))
            } else {
                settings.append(Setting(key: key, title: title, value: .yes(now.boolValue)))
            }
        }
    }
    static func folders(in folder: URL) -> [String] { ((try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []).filter { !$0.hasPrefix(".") }.sorted() }
    static func all(in folder: URL, stored: (String, String) -> Any?) -> [AddOn] {
        folders(in: folder).compactMap { name in
            func plist(_ file: String) -> [String: Any]? { NSDictionary(contentsOf: folder.appending(path: name).appending(path: file)) as? [String: Any] }
            guard let tile = plist("tile.plist"), let agent = plist("agent.plist") else { return nil }
            return AddOn(id: name, tile: tile, agent: agent, stored: stored)
        }
    }
}
