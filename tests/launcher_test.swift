// Runs the Mac launcher's own import and settings code in a scratch folder, and draws its window to pictures.
//   make launcher-test   (needs ../CORUM3)
import SwiftUI

func expect(_ ok: Bool, _ what: String) { print(ok ? "ok   " : "FAIL ", what); if !ok { failures += 1 } }
var failures = 0
let fm = FileManager.default, args = CommandLine.arguments
let real = URL(fileURLWithPath: args[1]), work = URL(fileURLWithPath: args[2])
let app = work.appendingPathComponent("app"), data = work.appendingPathComponent("data")
let target = data.appendingPathComponent("CORUM3"), saves = data.appendingPathComponent("userdata")
func failure(_ source: URL) -> String { do { try Importer.run(from: source, to: target, saves: saves, appFolder: app); return "" } catch { return error.localizedDescription } }
func folder(_ name: String, _ files: [String: Data]) throws -> URL {
    let at = work.appendingPathComponent(name)
    for (path, bytes) in files {
        let file = at.appendingPathComponent(path)
        try fm.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try bytes.write(to: file)
    }
    return at
}
func picture(_ name: String) { picture(name, LauncherView(game: Game())) }
func picture<V: View>(_ name: String, _ content: V) {
    let view = NSHostingView(rootView: content.colorScheme(.dark))
    let window = NSWindow(contentRect: .zero, styleMask: [.titled, .fullSizeContentView], backing: .buffered, defer: false)
    window.titleVisibility = .hidden; window.titlebarAppearsTransparent = true; window.appearance = NSAppearance(named: .darkAqua)
    window.contentView = view; window.setContentSize(view.fittingSize); view.layoutSubtreeIfNeeded()
    RunLoop.main.run(until: Date().addingTimeInterval(0.6))
    let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
    view.cacheDisplay(in: view.bounds, to: rep)
    try? rep.representation(using: .png, properties: [:])!.write(to: work.appendingPathComponent(name))
    print("      \(name): \(Int(view.bounds.width)) x \(Int(view.bounds.height))")
}

_ = NSApplication.shared
let exe = try Data(contentsOf: Importer.item("Corum3.exe", in: real.resolvingSymlinksInPath())!)
expect(Importer.check(target) == .missing, "first launch: no game files")
picture("first.png")
expect(failure(try folder("empty", ["x.txt": Data()])).contains("No Corum3.exe"), "folder without the game is refused")
expect(failure(try folder("other", ["Corum3.exe": Data("no".utf8), "Data/x": Data()])).contains("another version"), "another version is refused")
expect(failure(try folder("nodata", ["Corum3.exe": exe])).contains("Data folder is missing"), "incomplete copy is refused")
expect(!fm.fileExists(atPath: target.path), "refused imports leave nothing behind")

// The game as a link next to the app, with an older version's saves.
_ = try folder("app/userdata", ["save/Corum30.sav": Data("save".utf8), "display.txt": Data("848\n".utf8), "Corum3.ini": Data("ini".utf8)])
try fm.createSymbolicLink(at: app.appendingPathComponent("CORUM3"), withDestinationURL: real.resolvingSymlinksInPath())
expect(failure(app).isEmpty, "import from the folder around a linked game")
expect(Importer.check(target) == .ready && Importer.hasMusic(target), "game files are ready, with music")
expect((try? fm.destinationOfSymbolicLink(atPath: target.path)) == nil, "it is a real copy, not a link")
expect((try? Data(contentsOf: saves.appendingPathComponent("save/Corum30.sav"))) == Data("save".utf8), "older saves came along")
expect(fm.fileExists(atPath: app.appendingPathComponent("userdata/save/Corum30.sav").path), "and the originals are still there")
expect(Settings(folder: saves).aspect == .wide, "the older version's screen shape is kept")
var s = Settings(folder: saves); s.fullscreen = true; s.window = 1200; s.smooth = true; s.whole = true; s.vsync = true; s.stretch = true
try s.save(folder: saves); expect(Settings(folder: saves) == s, "settings are read back as saved")
try Data("mine".utf8).write(to: saves.appendingPathComponent("save/Corum30.sav"))
expect(failure(real.appendingPathComponent("Corum3.exe")).isEmpty, "import again, by picking Corum3.exe")
expect((try? Data(contentsOf: saves.appendingPathComponent("save/Corum30.sav"))) == Data("mine".utf8), "importing again never touches current saves")
expect(!failure(work.appendingPathComponent("other")).isEmpty && Importer.check(target) == .ready, "a failed import keeps the working one")
expect((try fm.contentsOfDirectory(atPath: data.path)).sorted() == ["CORUM3", "userdata"], "no temporary files left")
// 8bad is above 0x7fff: such ids are negative numbers in settings.txt.
let pad = Int(Int32(bitPattern: 0x8bad0001)), watcher = Game()
let end = Date().addingTimeInterval(5)
while !watcher.controllers.contains(where: { $0.id == pad }), Date() < end { RunLoop.main.run(until: Date().addingTimeInterval(0.1)) }
expect(watcher.controllers.contains(Controller(id: pad, name: "Test Pad")), "a connected controller is listed")
watcher.settings.controller = pad
expect(Settings(folder: saves).controller == pad, "the chosen controller is saved")
// The made-up controller presses RB (RC_PAD_PRESS) soon after the Buttons window opens; RB was quick item 2.
picture("buttons.png", ButtonsView(game: watcher) {})
watcher.listen(false); RunLoop.main.run(until: Date().addingTimeInterval(0.6))
watcher.listen(true); watcher.waiting = 0
let press = Date().addingTimeInterval(4)
while watcher.waiting != nil, Date() < press { RunLoop.main.run(until: Date().addingTimeInterval(0.05)) }
expect(watcher.settings.buttons == [10, 1, 2, 3, 6, 4, 9, 0, 30, 31, 8], "a pressed button is assigned, and trades places")
DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { watcher.waiting = 3 }
picture("waiting.png", ButtonsView(game: watcher) {})
expect(Settings(folder: saves).buttons == watcher.settings.buttons, "the buttons are saved")
picture("ready.png")
print(failures == 0 ? "all passed" : "\(failures) FAILED"); exit(failures == 0 ? 0 : 1)
