import CryptoKit
import Foundation

/// Copies the player's own game folder into the app's data folder. Only reads the chosen folder.
enum Importer {
    enum Files { case missing, unsupported, ready }
    struct Failure: LocalizedError {
        let errorDescription: String?
        init(_ text: String) { errorDescription = text }
    }

    /// A file or folder of that name, whatever its capitals.
    static func item(_ name: String, in folder: URL) -> URL? {
        (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil))?
            .first { $0.lastPathComponent.lowercased() == name.lowercased() }
    }
    static func check(_ folder: URL) -> Files {
        guard let exe = item("Corum3.exe", in: folder), let data = try? Data(contentsOf: exe) else { return .missing }
        return Insecure.SHA1.hash(data: data).map { String(format: "%02x", $0) }.joined() == GameInfo.exeSHA1 ? .ready : .unsupported
    }
    static func hasMusic(_ folder: URL) -> Bool { item("Music", in: folder).flatMap { item("track02.ogg", in: $0) } != nil }

    /// The nearest folder holding Corum3.exe: the chosen one, or one a few levels inside it.
    static func find(_ source: URL) -> URL? {
        let fm = FileManager.default
        func isFolder(_ url: URL) -> Bool { (try? url.resolvingSymlinksInPath().resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true }
        var level = [isFolder(source) ? source : source.deletingLastPathComponent()], seen = 0
        if !isFolder(source), source.lastPathComponent.lowercased() != "corum3.exe" { return nil }
        for _ in 0..<4 {
            if let hit = level.first(where: { item("Corum3.exe", in: $0.resolvingSymlinksInPath()) != nil }) { return hit }
            level = level.flatMap { (try? fm.contentsOfDirectory(at: $0.resolvingSymlinksInPath(), includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? [] }
                .filter { $0.pathExtension != "app" && isFolder($0) }
            seen += level.count
            if seen > 20_000 { return nil }
        }
        return nil
    }

    /// Copies next to `target` first, so a failed import never touches a working one.
    static func run(from source: URL, to target: URL, saves: URL, appFolder: URL) throws {
        let fm = FileManager.default, staging = target.appendingPathExtension("importing")
        guard let link = find(source) else {
            throw Failure("No Corum3.exe in “\(source.lastPathComponent)”. Choose the game’s folder. If it’s a .zip or .rar archive, extract it first.")
        }
        let game = link.resolvingSymlinksInPath()                       // a link would only be copied as a link
        guard check(game) == .ready else { throw Failure("This is another version of the game. This app needs the English one, “Full-rip With an English Translation”.") }
        guard item("Data", in: game) != nil else { throw Failure("The Data folder is missing from “\(link.lastPathComponent)”. Copy the whole game.") }
        if game != target.resolvingSymlinksInPath() {
            try fm.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
            try? fm.removeItem(at: staging)
            defer { try? fm.removeItem(at: staging) }
            try fm.copyItem(at: game, to: staging)
            if fm.fileExists(atPath: target.path) { _ = try fm.replaceItemAt(target, withItemAt: staging) }
            else { try fm.moveItem(at: staging, to: target) }
        }
        if ProcessInfo.processInfo.environment["RECOMPLAUNCHER"] != nil { return }     // it carries saves over itself
        try bringSaves(to: saves, from: [appFolder, link.deletingLastPathComponent(), game.deletingLastPathComponent()])
    }

    /// Older versions kept saves in a "userdata" folder next to the game: copies them once, if there are none here yet.
    static func bringSaves(to saves: URL, from places: [URL]) throws {
        let fm = FileManager.default
        func has(_ folder: URL) -> Bool {
            ((try? fm.contentsOfDirectory(atPath: folder.appendingPathComponent("save").path)) ?? []).contains { $0.lowercased().hasSuffix(".sav") }
        }
        guard !has(saves), let old = places.map({ $0.appendingPathComponent("userdata") }).first(where: { $0.path != saves.path && has($0) }) else { return }
        try fm.createDirectory(at: saves, withIntermediateDirectories: true)
        for name in try fm.contentsOfDirectory(atPath: old.path) where !name.hasPrefix(".") {
            let to = saves.appendingPathComponent(name)
            if name == "save" { try? fm.removeItem(at: to) }            // has no saves: checked above
            if !fm.fileExists(atPath: to.path) { try fm.copyItem(at: old.appendingPathComponent(name), to: to) }
        }
    }
}
