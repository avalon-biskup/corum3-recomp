import SwiftUI

enum GameInfo {
    static let name = "Corum III"
    static let about = "The 1999 game as a native program, rebuilt by static recompilation."
    static let page = "github.com/avalon-biskup/corum3-recomp"
    static let rights = "A fan project. Corum III is © 1999 Hicom Entertainment."
    static let exeSHA1 = "36bdaf2d8487d2978ae034d46fc80038bdd57da1"   // the Corum3.exe the program was translated from
    static let accent = Color(red: 0.80, green: 0.40, blue: 0.08)
    static let background = Color(red: 0.059, green: 0.059, blue: 0.059)
}

/// The game always draws 480 lines; a wider shape shows more of the map.
enum Aspect: Int, CaseIterable, Identifiable {
    case original = 640, tall = 768, wide = 848
    var id: Int { rawValue }
    var label: String { self == .original ? "4:3" : self == .tall ? "16:10" : "16:9" }
}

/// A connected controller; its id stands for the maker and model (runtime/pad.c).
struct Controller: Identifiable, Equatable {
    static let any = 0, none = -1
    let id: Int
    let name: String
}

/// What a controller button can do in the game. The left stick and the D-pad always move (runtime/pad.c).
struct Action {
    let key: String
    let label: String
    let standard: Int
    static let all = [Action(key: "pad_act", label: "Attack, talk, confirm", standard: 0), Action(key: "pad_back", label: "Go back", standard: 1),
                      Action(key: "pad_c", label: "C key", standard: 2), Action(key: "pad_s", label: "S key", standard: 3),
                      Action(key: "pad_menu", label: "Menu", standard: 6), Action(key: "pad_status", label: "Show or hide the status display", standard: 4),
                      Action(key: "pad_item1", label: "Quick item 1", standard: 9), Action(key: "pad_item2", label: "Quick item 2", standard: 10),
                      Action(key: "pad_item3", label: "Quick item 3", standard: 30), Action(key: "pad_item4", label: "Quick item 4", standard: 31),
                      Action(key: "pad_item5", label: "Quick item 5", standard: 8)]
    /// SDL's button numbers, with Xbox names; 30 and 31 are the triggers.
    static func name(_ control: Int) -> String {
        [0: "A", 1: "B", 2: "X", 3: "Y", 4: "Back", 6: "Start", 7: "Left stick click", 8: "Right stick click", 9: "LB", 10: "RB", 15: "Extra button",
         16: "Paddle 1", 17: "Paddle 2", 18: "Paddle 3", 19: "Paddle 4", 20: "Touchpad", 30: "LT", 31: "RT"][control] ?? "None"
    }
}

/// Asks the game program which controllers are connected, now and whenever that changes, and which buttons are pressed.
final class ControllerWatch {
    private let process = Process(), input = Pipe(), output = Pipe()
    private var text = Data(), list: [Controller] = []

    init?(program: URL, changed: @escaping ([Controller]) -> Void, pressed: @escaping (_ controller: Int, _ control: Int) -> Void) {
        process.executableURL = program
        process.arguments = ["--controllers"]
        process.standardInput = input       // the program ends when this closes
        process.standardOutput = output
        process.standardError = FileHandle.nullDevice
        output.fileHandleForReading.readabilityHandler = { [weak self] file in
            let data = file.availableData
            guard let self = self, !data.isEmpty else { file.readabilityHandler = nil; return }
            self.text.append(data)
            // A list is "id name" lines, then an empty line; "! id control" is a press.
            while let end = self.text.firstIndex(of: 10) {
                let line = String(decoding: self.text[self.text.startIndex..<end], as: UTF8.self)
                self.text = Data(self.text[(end + 1)...])
                let parts = line.split(separator: " ", maxSplits: 1).map(String.init)
                if line.isEmpty {
                    let list = self.list
                    self.list = []
                    DispatchQueue.main.async { changed(list) }
                } else if line.hasPrefix("! ") {
                    let numbers = parts[1].split(separator: " ").compactMap { Int($0) }
                    if numbers.count == 2 { DispatchQueue.main.async { pressed(numbers[0], numbers[1]) } }
                } else if parts.count == 2, let id = Int(parts[0]), !self.list.contains(where: { $0.id == id }) {
                    self.list.append(Controller(id: id, name: parts[1]))
                }
            }
        }
        do { try process.run() } catch { return nil }
        _ = fcntl(input.fileHandleForWriting.fileDescriptor, F_SETNOSIGPIPE, 1)
    }
    /// Presses are only reported between listen(true) and listen(false).
    func listen(_ on: Bool) { _ = write(input.fileHandleForWriting.fileDescriptor, on ? "+" : "-", 1) }
    func stop() {
        output.fileHandleForReading.readabilityHandler = nil
        input.fileHandleForWriting.closeFile()
        process.waitUntilExit()
    }
}

/// userdata/settings.txt, "key=number" lines read by read_settings in runtime/user.c.
struct Settings: Equatable {
    static let windowHeights = [480, 720, 960, 1200, 1440]
    var aspect = Aspect.original
    var fullscreen = false
    var window = 960
    var stretch = false
    var smooth = false
    var whole = false
    var vsync = false
    var controller = Controller.any
    var buttons = Action.all.map(\.standard)

    init() {}
    init(folder: URL) {
        func text(_ name: String) -> String? { try? String(contentsOf: folder.appendingPathComponent(name), encoding: .utf8) }
        guard let file = text("settings.txt") else {
            // Older versions only kept the width.
            if let w = text("display.txt").flatMap({ Int($0.trimmingCharacters(in: .whitespacesAndNewlines)) }) { aspect = Aspect(rawValue: w) ?? .original }
            return
        }
        for line in file.split(whereSeparator: \.isNewline) {
            let pair = line.split(separator: "=").map { $0.trimmingCharacters(in: .whitespaces) }
            guard pair.count == 2, let n = Int(pair[1]) else { continue }
            switch pair[0] {
            case "width": aspect = Aspect(rawValue: n) ?? .original
            case "window": window = Self.windowHeights.contains(n) ? n : 960
            case "fullscreen": fullscreen = n != 0
            case "stretch": stretch = n != 0
            case "smooth": smooth = n != 0
            case "whole": whole = n != 0
            case "vsync": vsync = n != 0
            case "controller": controller = n
            case let key: if let i = Action.all.firstIndex(where: { $0.key == key }) { buttons[i] = n }
            }
        }
    }
    func save(folder: URL) throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let lines = [("width", aspect.rawValue), ("window", window), ("fullscreen", fullscreen ? 1 : 0), ("stretch", stretch ? 1 : 0),
                     ("smooth", smooth ? 1 : 0), ("whole", whole ? 1 : 0), ("vsync", vsync ? 1 : 0), ("controller", controller)]
            + zip(Action.all, buttons).map { ($0.key, $1) }
        try lines.map { "\($0.0)=\($0.1)\n" }.joined().write(to: folder.appendingPathComponent("settings.txt"), atomically: true, encoding: .utf8)
    }
    /// If another action has this button, the two trade places, so every action keeps one.
    mutating func assign(_ control: Int, to action: Int) {
        if let other = buttons.firstIndex(of: control) { buttons[other] = buttons[action] }
        buttons[action] = control
    }
    func windowLabel(_ height: Int) -> String { "\(aspect.rawValue * height / 480) × \(height)" }
}
