import AppKit

/// Game files, import and launching.
final class Game: ObservableObject {
    @Published private(set) var files = Importer.Files.missing
    @Published private(set) var music = true
    @Published private(set) var importing = false
    @Published private(set) var running = false
    @Published var error: String?
    @Published private(set) var controllers: [Controller] = []
    private var watch: ControllerWatch?
    /// The action that takes the next button pressed, in the Buttons window.
    @Published var waiting: Int?
    /// The controllers the game would use now.
    var usable: [Controller] { controllers.filter { settings.controller == Controller.any || settings.controller == $0.id } }
    @Published var settings: Settings { didSet { if settings != oldValue { saveSettings() } } }

    // CORUM_DATA is for tests; RecompLauncher keeps everything the game writes in RECOMPLAUNCHER_DATA.
    static let dataFolder = ["CORUM_DATA", "RECOMPLAUNCHER_DATA"].lazy.compactMap { ProcessInfo.processInfo.environment[$0] }.first { !$0.isEmpty }.map { URL(fileURLWithPath: $0) }
        ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent(GameInfo.name)
    static let imported = dataFolder.appendingPathComponent("CORUM3")
    static let saves = dataFolder.appendingPathComponent("userdata")
    static let log = dataFolder.appendingPathComponent("corum3.log")
    static let appFolder = Bundle.main.bundleURL.deletingLastPathComponent()
    static let program = Bundle.main.executableURL!.deletingLastPathComponent().appendingPathComponent("corum3")

    init() {
        settings = Settings(folder: Self.saves)
        refresh()
        watchControllers()
    }
    private func watchControllers() {
        watch = ControllerWatch(program: Self.program, changed: { [weak self] in
            self?.controllers = $0
            if self?.usable.isEmpty == true { self?.waiting = nil }
        }, pressed: { [weak self] in self?.pressed($1, on: $0) })
    }
    func listen(_ on: Bool) {
        waiting = nil
        watch?.listen(on)
    }
    private func pressed(_ control: Int, on controller: Int) {
        guard let action = waiting, usable.contains(where: { $0.id == controller }) else { return }
        waiting = nil
        settings.assign(control, to: action)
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
        process.executableURL = Self.program
        process.arguments = [Self.imported.path]
        process.environment = ProcessInfo.processInfo.environment.merging(["CORUM_USER": Self.saves.path]) { $1 }
        FileManager.default.createFile(atPath: Self.log.path, contents: nil)
        if let log = try? FileHandle(forWritingTo: Self.log) { process.standardError = log }
        process.terminationHandler = { finished in
            let crashed = finished.terminationReason == .uncaughtSignal || finished.terminationStatus != 0
            DispatchQueue.main.async { self.gameEnded(crashed: crashed) }
        }
        watch?.stop()       // the controller is the game's now
        watch = nil
        do {
            try process.run()
            running = true
            // The game has its own Dock icon while it runs.
            NSApp.windows.forEach { $0.orderOut(nil) }
            NSApp.setActivationPolicy(.accessory)
        } catch {
            self.error = "Couldn’t start the game: \(error.localizedDescription)"
            watchControllers()
        }
    }

    /// --play [--game=folder]: becomes the game at once, without the window. Exit codes 20 and 21 are explained in recomplauncher.json.
    static func playNow(_ arguments: [String]) -> Never {
        let given = arguments.first { $0.hasPrefix("--game=") }.map { URL(fileURLWithPath: String($0.dropFirst(7))) }
        try? FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        freopen(log.path, "w", stderr)
        setvbuf(stderr, nil, _IONBF, 0)
        func stop(_ code: Int32, _ why: String) -> Never { fputs(why + "\n", stderr); exit(code) }
        guard let game = (given.map(Importer.find) ?? imported)?.resolvingSymlinksInPath(), Importer.item("Data", in: game) != nil else { stop(20, "The game files were not found.") }
        switch Importer.check(game) {
        case .missing: stop(20, "Corum3.exe was not found.")
        case .unsupported: stop(21, "This is another version of the game.")
        case .ready: break
        }
        setenv("CORUM_USER", saves.path, 1)
        let program = Self.program.path
        var words = [strdup(program), strdup(game.path), nil]
        execv(program, &words)
        stop(1, "Couldn’t start the game: \(String(cString: strerror(errno)))")
    }

    private func gameEnded(crashed: Bool) {
        running = false
        guard crashed else { NSApp.terminate(nil); return }
        watchControllers()
        error = "The game stopped unexpectedly. corum3.log, in the game data folder, says why."
        NSApp.setActivationPolicy(.regular)
        NSApp.windows.first { $0.canBecomeMain }?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }
}
