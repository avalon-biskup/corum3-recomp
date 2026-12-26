import SwiftUI
import UniformTypeIdentifiers

/// Artwork, two columns of settings, Play: the After Burner Climax launcher's design, kept to what macOS 11 has.
struct LauncherView: View {
    @ObservedObject var game: Game
    @State private var dropTargeted = false

    var body: some View {
        VStack(spacing: 0) {
            header
            VStack(spacing: 18) {
                HStack(alignment: .top, spacing: 36) {
                    display
                    graphics
                }
                footer
            }
            // The hidden title bar still adds its height below the content.
            .padding([.horizontal, .top], 24)
        }
        .frame(width: 740)
        .frame(maxHeight: .infinity, alignment: .top)
        .background(GameInfo.background.edgesIgnoringSafeArea(.all))
        .accentColor(GameInfo.accent)
        .onDrop(of: [.fileURL], isTargeted: $dropTargeted) { items in
            guard let item = items.first else { return false }
            _ = item.loadObject(ofClass: URL.self) { url, _ in
                if let url = url { DispatchQueue.main.async { game.importFiles(from: url) } }
            }
            return true
        }
        .overlay(Group { if dropTargeted { Rectangle().strokeBorder(GameInfo.accent, lineWidth: 4) } })
        .edgesIgnoringSafeArea(.all)
    }

    private var header: some View {
        Image(nsImage: NSImage(named: "header.jpg") ?? NSImage())
            .resizable()
            .interpolation(.high)
            .aspectRatio(contentMode: .fill)
            .frame(width: 740, height: 416)
            .clipped()
            .overlay(LinearGradient(gradient: Gradient(colors: [GameInfo.background.opacity(0), GameInfo.background]), startPoint: .top, endPoint: .bottom)
                        .frame(height: 90), alignment: .bottom)
            .accessibilityLabel(Text(GameInfo.name))
    }

    private var display: some View {
        Column("Display") {
            Row("Aspect ratio") {
                Picker("Aspect ratio", selection: $game.settings.aspect) {
                    ForEach(Aspect.allCases) { Text($0.label).tag($0) }
                }.pickerStyle(SegmentedPickerStyle()).help("Wider shapes show more of the map. Movies always play in 4:3.")
            }
            Row("Mode") {
                Picker("Mode", selection: $game.settings.fullscreen) {
                    Text("Window").tag(false)
                    Text("Full screen").tag(true)
                }.pickerStyle(SegmentedPickerStyle())
            }
            Row("Window size") {
                Picker("Window size", selection: $game.settings.window) {
                    ForEach(Settings.windowHeights, id: \.self) { Text(game.settings.windowLabel($0)).tag($0) }
                }.disabled(game.settings.fullscreen)
            }
            Row("Other screen shapes") {
                Picker("Other screen shapes", selection: $game.settings.stretch) {
                    Text("Black bars").tag(false)
                    Text("Stretch").tag(true)
                }
            }
        }
    }

    private var graphics: some View {
        Column("Graphics and controller") {
            Row("Pixels") {
                Picker("Pixels", selection: $game.settings.smooth) {
                    Text("Sharp").tag(false)
                    Text("Smooth").tag(true)
                }.pickerStyle(SegmentedPickerStyle())
            }
            Row("Whole-number scaling") {
                Toggle("Whole-number scaling", isOn: $game.settings.whole).toggleStyle(SwitchToggleStyle(tint: GameInfo.accent))
                    .disabled(game.settings.stretch)
                    .help("Every pixel the same size, with black bars around the picture.")
            }
            Row("VSync") { Toggle("VSync", isOn: $game.settings.vsync).toggleStyle(SwitchToggleStyle(tint: GameInfo.accent)) }
            Row("Controller") {
                Picker("Controller", selection: $game.settings.controller) {
                    Text("Automatic").tag(Controller.any)
                    Text("Off").tag(Controller.none)
                    ForEach(game.controllers) { Text($0.name).tag($0.id) }
                    if missing { Text("Not connected").tag(game.settings.controller) }
                }.help("Automatic uses any controller, even one connected while you play.")
            }
        }
    }

    /// The chosen controller isn't connected now.
    private var missing: Bool {
        let id = game.settings.controller
        return id != Controller.any && id != Controller.none && !game.controllers.contains { $0.id == id }
    }

    private var footer: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 3) {
                Text(status).font(.callout).fixedSize(horizontal: false, vertical: true)
                if let error = game.error {
                    Text(error).font(.callout).foregroundColor(Color(red: 1, green: 0.55, blue: 0.45))
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            Spacer(minLength: 12)
            if game.importing { ProgressView().controlSize(.small) }
            if game.files == .ready {
                Button("Replace Files…") { game.chooseFiles() }.controlSize(.large).disabled(game.importing)
                Button { game.play() } label: { Text("Play").frame(width: 110) }
                    .modifier(Prominent()).keyboardShortcut(.defaultAction).disabled(game.importing || game.running)
            } else {
                Button("Import Game Files…") { game.chooseFiles() }
                    .modifier(Prominent()).keyboardShortcut(.defaultAction).disabled(game.importing)
            }
        }
        .frame(minHeight: 44)
    }

    private var status: String {
        if game.importing { return "Importing game files…" }
        switch game.files {
        case .ready: return game.music ? "Ready to play" : "Ready to play, without music: the game files have no Music folder."
        case .missing: return "Import your Corum III game folder to play (English full-rip version)."
        case .unsupported: return "The imported game files are a version this app can’t run. It needs the English full-rip."
        }
    }
}

private struct Prominent: ViewModifier {
    func body(content: Content) -> some View {
        if #available(macOS 12, *) { content.buttonStyle(.borderedProminent).tint(GameInfo.accent).controlSize(.large) }
        else { content.controlSize(.large) }
    }
}

private struct Column<Content: View>: View {
    let title: String
    let content: Content
    init(_ title: String, @ViewBuilder content: () -> Content) { self.title = title; self.content = content() }
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(Font.title3.weight(.semibold)).accessibilityAddTraits(.isHeader)
            content
        }.frame(maxWidth: .infinity)
    }
}

private struct Row<Content: View>: View {
    let label: String
    let content: Content
    init(_ label: String, @ViewBuilder content: () -> Content) { self.label = label; self.content = content() }
    var body: some View {
        HStack {
            Text(label).accessibilityHidden(true)
            Spacer()
            content.labelsHidden().frame(width: 160, alignment: .trailing)
        }.frame(height: 24)
    }
}
