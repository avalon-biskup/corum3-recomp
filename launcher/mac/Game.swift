import AppKit

/// Game files, import and launching.
final class Game: ObservableObject {
    @Published private(set) var files = Importer.Files.missing
    @Published private(set) var music = true
    @Published private(set) var importing = false
    @Published private(set) var running = false
    @Published var error: String?
    @Published var settings: Settings { didSet { if settings != oldValue { saveSettings() } } }

    static let dataFolder = ProcessInfo.processInfo.environment["CORUM_DATA"].map { URL(fileURLWithPath: $0) }     // for tests
        ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent(GameInfo.name)
    static let imported = dataFolder.appendingPathComponent("CORUM3")
    static let saves = dataFolder.appendingPathComponent("userdata")
    static let log = dataFolder.appendingPathComponent("corum3.log")
    static let appFolder = Bundle.main.bundleURL.deletingLastPathComponent()

    init() {
        settings = Settings(folder: Self.saves)
        refresh()
    }
    private func refresh() {
        files = Importer.check(Self.imported)
        music = Importer.hasMusic(Self.imported)
    }

    func chooseFiles() {
        guard !importing, !running else { return }
        let panel = NSOpenPanel()
        panel.message = "Choose your Corum III folder: the one with Corum3.exe, Data and Music"
        panel.prompt = "Import"
        panel.canChooseDirectories = true
        panel.directoryURL = Self.appFolder
        if panel.runModal() == .OK, let url = panel.url { importFiles(from: url) }
    }

    func importFiles(from source: URL) {
        guard !importing, !running else { return }
        importing = true
        error = nil
        DispatchQueue.global(qos: .userInitiated).async {
            let result = Result { try Importer.run(from: source, to: Self.imported, saves: Self.saves, appFolder: Self.appFolder) }
            DispatchQueue.main.async {
                self.importing = false
                if case .failure(let e) = result { self.error = e.localizedDescription } else { self.settings = Settings(folder: Self.saves) }
                self.refresh()
            }
        }
    }

    func showData() {
        try? FileManager.default.createDirectory(at: Self.dataFolder, withIntermediateDirectories: true)
        NSWorkspace.shared.open(Self.dataFolder)
    }

    private func saveSettings() {
        do { try settings.save(folder: Self.saves) } catch { self.error = "Couldn’t save the settings: \(error.localizedDescription)" }
    }

    func play() {
        guard files == .ready, !running, !importing else { return }
        error = nil
        saveSettings()
        let process = Process()
        process.executableURL = Bundle.main.executableURL!.deletingLastPathComponent().appendingPathComponent("corum3")
        process.arguments = [Self.imported.path]
        process.environment = ProcessInfo.processInfo.environment.merging(["CORUM_USER": Self.saves.path]) { $1 }
        FileManager.default.createFile(atPath: Self.log.path, contents: nil)
        if let log = try? FileHandle(forWritingTo: Self.log) { process.standardError = log }
        process.terminationHandler = { finished in
            let crashed = finished.terminationReason == .uncaughtSignal || finished.terminationStatus != 0
            DispatchQueue.main.async { self.gameEnded(crashed: crashed) }
        }
        do {
            try process.run()
            running = true
            // The game has its own Dock icon while it runs.
            NSApp.windows.forEach { $0.orderOut(nil) }
            NSApp.setActivationPolicy(.accessory)
        } catch {
            self.error = "Couldn’t start the game: \(error.localizedDescription)"
        }
    }

    private func gameEnded(crashed: Bool) {
        running = false
        guard crashed else { NSApp.terminate(nil); return }
        error = "The game stopped unexpectedly. corum3.log, in the game data folder, says why."
        NSApp.setActivationPolicy(.regular)
        NSApp.windows.first { $0.canBecomeMain }?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }
}
