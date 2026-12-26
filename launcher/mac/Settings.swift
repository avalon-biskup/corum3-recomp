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
            default: break
            }
        }
    }
    func save(folder: URL) throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let lines = [("width", aspect.rawValue), ("window", window), ("fullscreen", fullscreen ? 1 : 0), ("stretch", stretch ? 1 : 0),
                     ("smooth", smooth ? 1 : 0), ("whole", whole ? 1 : 0), ("vsync", vsync ? 1 : 0)]
        try lines.map { "\($0.0)=\($0.1)\n" }.joined().write(to: folder.appendingPathComponent("settings.txt"), atomically: true, encoding: .utf8)
    }
    func windowLabel(_ height: Int) -> String { "\(aspect.rawValue * height / 480) × \(height)" }
}
