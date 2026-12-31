// SPDX-License-Identifier: BSD-2-Clause-Patent
// An add-on is a folder in ~/Library/Application Support/Tablet Controls/Add-ons. In it: agent.plist, the launchd job of the add-on's own program, and tile.plist,
// what the panel shows for it: a title, a symbol, one line, and settings in the program's own preferences. The panel starts and stops that job and
// writes those settings. Nothing of an add-on is loaded into the panel. No folder, no tile, and no word about it.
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
    var on = false

    /// nil when a part is missing or makes no sense. `stored`: the program's own settings; what is not there has its usual value.
    init?(id: String, tile: [String: Any], agent: [String: Any], stored: (String, String) -> Any?) {
        func text(_ key: String, _ most: Int) -> String? { (tile[key] as? String).flatMap { (1...most).contains($0.count) ? $0 : nil } }
        guard let title = text("Title", 24), let symbol = text("Symbol", 60), let line = text("Line", 160), let domain = text("Domain", 100),
              let job = agent["Label"] as? String, !job.isEmpty, !job.contains("/"), !job.hasPrefix("com.apple."), !domain.hasPrefix("com.apple."), !domain.contains("/"), domain != "NSGlobalDomain" else { return nil }
        self.id = id; self.title = title; self.symbol = symbol; self.line = line; self.job = job; self.domain = domain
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
    static func all(in folder: URL, stored: (String, String) -> Any?) -> [AddOn] {
        let names = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
        return names.sorted().compactMap { name in
            func plist(_ file: String) -> [String: Any]? { NSDictionary(contentsOf: folder.appending(path: name).appending(path: file)) as? [String: Any] }
            guard !name.hasPrefix("."), let tile = plist("tile.plist"), let agent = plist("agent.plist") else { return nil }
            return AddOn(id: name, tile: tile, agent: agent, stored: stored)
        }
    }
}
