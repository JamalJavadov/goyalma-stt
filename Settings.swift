import SwiftUI
import AVFoundation
import ServiceManagement
import Carbon.HIToolbox

/// Everything the main window shows. Actions are supplied by the app, so previews never touch real settings.
final class SettingsModel: ObservableObject {
    enum Access { case granted, needed, denied }
    @Published var enabled = true
    @Published var modifier = optionKey
    @Published var key = kVK_Space
    @Published var available = true
    @Published var autoPaste = true
    @Published var launch = false
    @Published var microphone = Access.granted
    @Published var accessibility = Access.granted

    var onShortcut: (() -> Void)?
    var onAutoPaste: (() -> Void)?
    var onLaunch: (() -> Void)?
    var onMicrophone: (() -> Void)?
    var onAccessibility: (() -> Void)?

    var modifierName: String { Shortcut.modifiers.first { $0.flags == modifier }?.name ?? "⌥ Option" }
    var keyName: String { Shortcut.keys.first { $0.code == key }?.name ?? "Space" }
    var usable: Bool { enabled && available }
}

struct SettingsView: View {
    @ObservedObject var model: SettingsModel
    /// Menus are live controls and cannot be drawn into a picture; previews draw only their labels.
    static var picture = false
    static let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? ""

    var body: some View {
        VStack(spacing: 15) {
            header
            hero
            shortcut
            behaviour
            access
            footer
        }
        .padding(.horizontal, 24).padding(.top, 38).padding(.bottom, 16)
        .frame(width: 580)
        .background(alignment: .top) {
            ZStack {
                Theme.base
                RadialGradient(colors: [Theme.primary.opacity(0.26), .clear], center: UnitPoint(x: 0.9, y: -0.05),
                               startRadius: 0, endRadius: 460)
            }
        }
        .environment(\.colorScheme, .dark)
        .tint(Theme.primary)
    }

    private var ready: Bool { model.microphone == .granted }

    private var header: some View {
        HStack(spacing: 13) {
            Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 50, height: 50).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 2) {
                Text("GöyAlma Speech to Text").font(.system(size: 18, weight: .bold)).foregroundStyle(Theme.text)
                Text("Azərbaycan dilində danış, mətn özü yazılsın").font(.system(size: 12.5)).foregroundStyle(Theme.muted)
            }
            Spacer()
            HStack(spacing: 7) {
                Image(systemName: ready ? "checkmark.circle.fill" : "exclamationmark.circle.fill")
                    .foregroundStyle(ready ? Theme.good : Theme.sky)
                Text(ready ? "Hazırdır" : "İcazə lazımdır").foregroundStyle(Theme.text)
            }
            .font(.system(size: 12, weight: .semibold))
            .padding(.horizontal, 12).frame(height: 28)
            .background(Capsule().fill(Theme.panel)).overlay(Capsule().strokeBorder(Theme.line))
        }
    }

    private var hero: some View {
        VStack(spacing: 14) {
            HStack(spacing: 11) {
                if model.usable {
                    Keycap(title: model.modifierName, large: true)
                    Text("+").font(.system(size: 17, weight: .medium)).foregroundStyle(Theme.muted)
                    Keycap(title: model.keyName, large: true)
                    Text("bas və danış").font(.system(size: 17, weight: .semibold)).foregroundStyle(Theme.text).padding(.leading, 5)
                } else {
                    Image(systemName: "mic.fill").font(.system(size: 17, weight: .semibold)).foregroundStyle(Theme.sky)
                    Text("Menyu sətrindəki mikrofona kliklə və danış").font(.system(size: 17, weight: .semibold))
                        .foregroundStyle(Theme.text)
                }
            }
            .frame(height: 41)
            HStack(alignment: .top, spacing: 0) {
                step("character.cursor.ibeam", "Kursoru qoy", "Yazmaq istədiyin yerə")
                step("waveform", "Danış", "10 dəqiqəyə qədər")
                step("checkmark", "Space ilə bitir", model.autoPaste ? "Mətn kursora yazılır" : "Mətn panoya köçürülür")
            }
        }
        .padding(.vertical, 17).frame(maxWidth: .infinity)
        .background(RoundedRectangle(cornerRadius: 16, style: .continuous)
            .fill(LinearGradient(colors: [Theme.hex(0x17306E), Theme.hex(0x0D1C44)], startPoint: .topLeading, endPoint: .bottomTrailing)))
        .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(Theme.sky.opacity(0.28)))
    }

    private func step(_ icon: String, _ title: String, _ detail: String) -> some View {
        VStack(spacing: 4) {
            Image(systemName: icon).font(.system(size: 15, weight: .semibold)).foregroundStyle(Theme.sky).frame(height: 20)
            Text(title).font(.system(size: 13, weight: .semibold)).foregroundStyle(Theme.text)
            Text(detail).font(.system(size: 12)).foregroundStyle(Theme.hex(0xC3D0E8))
        }
        .frame(maxWidth: .infinity).accessibilityElement(children: .combine)
    }

    private var shortcut: some View {
        Card(title: "Qısayol") {
            Row(title: "Qısayolla başlat və bitir", detail: status, alert: model.enabled && !model.available) {
                Toggle("Qısayolla başlat və bitir", isOn: bind(\.enabled) { $0.onShortcut?() }).toggleStyle(BrandSwitch())
            }
            Separator()
            HStack(spacing: 10) {
                picker("1-ci düymə", model.modifierName) {
                    ForEach(Shortcut.modifiers, id: \.flags) { item in
                        Button(item.name) { model.modifier = item.flags; model.onShortcut?() }
                    }
                }
                Text("+").font(.system(size: 15, weight: .medium)).foregroundStyle(Theme.muted)
                picker("2-ci düymə", model.keyName) {
                    keys(Shortcut.keys.prefix(3))
                    Menu("Hərflər") { keys(Shortcut.keys[3..<29]) }
                    Menu("Rəqəmlər") { keys(Shortcut.keys[29..<39]) }
                    Menu("F1 – F12") { keys(Shortcut.keys[39...]) }
                }
            }
            .padding(.horizontal, 16).padding(.vertical, 10)
            .disabled(!model.enabled).opacity(model.enabled ? 1 : 0.45)
        }
    }

    private var status: String {
        if !model.enabled { return "Söndürülüb. Menyu sətrindəki mikrofona kliklə" }
        if !model.available { return "Bu birləşmə başqa proqramda məşğuldur. Başqa düymə seç" }
        return "Eyni düymələr yazını həm başladır, həm bitirir"
    }

    private func keys(_ items: ArraySlice<(name: String, code: Int)>) -> some View {
        ForEach(items, id: \.code) { item in
            Button(item.name) { model.key = item.code; model.onShortcut?() }
        }
    }

    private func picker<Items: View>(_ label: String, _ value: String, @ViewBuilder items: () -> Items) -> some View {
        let failed = model.enabled && !model.available
        let field = HStack {
            Text(label).font(.system(size: 12)).foregroundStyle(Theme.muted)
            Spacer()
            Text(value).font(.system(size: 13, weight: .semibold)).foregroundStyle(Theme.text)
            Image(systemName: "chevron.up.chevron.down").font(.system(size: 9.5, weight: .bold)).foregroundStyle(Theme.muted)
        }
        .padding(.horizontal, 12).frame(height: 36)
        .background(RoundedRectangle(cornerRadius: 9, style: .continuous).fill(Theme.raised))
        .overlay(RoundedRectangle(cornerRadius: 9, style: .continuous)
            .strokeBorder(failed ? Theme.bad : Theme.edge.opacity(0.9), lineWidth: failed ? 1.5 : 1))
        .contentShape(Rectangle())
        return Group {
            if Self.picture { field } else {
                Menu(content: items) { field }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden)
            }
        }
        .accessibilityLabel(label).accessibilityValue(value)
    }

    private var behaviour: some View {
        Card(title: "Yazı") {
            Row(title: "Kursora avtomatik yaz", detail: "Söndürsən, mətn yalnız panoya köçürülür (⌘V)") {
                Toggle("Kursora avtomatik yaz", isOn: bind(\.autoPaste) { $0.onAutoPaste?() }).toggleStyle(BrandSwitch())
            }
            Separator()
            Row(title: "Mac açılanda başlat", detail: "Proqram menyu sətrində hazır gözləyir") {
                Toggle("Mac açılanda başlat", isOn: bind(\.launch) { $0.onLaunch?() }).toggleStyle(BrandSwitch())
            }
        }
    }

    private var access: some View {
        Card(title: "İcazələr") {
            Row(title: "Mikrofon", detail: "Danışığını eşitmək üçün") { grant(model.microphone) { model.onMicrophone?() } }
            Separator()
            Row(title: "Accessibility", detail: "Mətni kursorun olduğu yerə yazmaq üçün") {
                grant(model.accessibility) { model.onAccessibility?() }
            }
        }
    }

    @ViewBuilder private func grant(_ state: SettingsModel.Access, _ action: @escaping () -> Void) -> some View {
        if state == .granted {
            HStack(spacing: 6) {
                Image(systemName: "checkmark.circle.fill").foregroundStyle(Theme.good)
                Text("Verilib").foregroundStyle(Theme.text)
            }
            .font(.system(size: 12.5, weight: .semibold)).frame(height: 30)
        } else {
            Button(state == .needed ? "İcazə ver" : "Parametrləri aç", action: action).buttonStyle(BrandButton())
        }
    }

    private var footer: some View {
        HStack(spacing: 7) {
            Image(systemName: "lock.fill").font(.system(size: 10.5))
            Text("Səs və mətn bu Mac-də qalır")
            Spacer()
            Text("Versiya \(Self.version)")
            Text("·")
            link("GitHub", "https://github.com/JamalJavadov/goyalma-stt")
            Text("·")
            link("itsgoyalma.com", "https://itsgoyalma.com")
        }
        .font(.system(size: 12)).foregroundStyle(Theme.muted).padding(.horizontal, 4)
    }

    @ViewBuilder private func link(_ title: String, _ address: String) -> some View {
        if Self.picture { Text(title).foregroundStyle(Theme.sky) } else {
            Link(title, destination: URL(string: address)!).foregroundStyle(Theme.sky)
        }
    }

    private func bind(_ path: ReferenceWritableKeyPath<SettingsModel, Bool>, _ change: @escaping (SettingsModel) -> Void) -> Binding<Bool> {
        Binding(get: { model[keyPath: path] }, set: { model[keyPath: path] = $0; change(model) })
    }
}

final class SettingsWindow: NSWindowController {
    init(model: SettingsModel) {
        let host = NSHostingController(rootView: SettingsView(model: model))
        host.safeAreaRegions = []
        host.sizingOptions = .preferredContentSize
        let window = NSWindow(contentViewController: host)
        window.styleMask = [.titled, .closable, .miniaturizable, .fullSizeContentView]
        window.title = "GöyAlma Speech to Text"
        window.titleVisibility = .hidden
        window.titlebarAppearsTransparent = true
        window.isMovableByWindowBackground = true
        window.appearance = NSAppearance(named: .darkAqua)
        window.backgroundColor = NSColor(Theme.base)
        window.isReleasedWhenClosed = false
        super.init(window: window)
    }
    required init?(coder: NSCoder) { nil }

    func present() {
        guard let window else { return }
        NSApp.activate(ignoringOtherApps: true)
        if !window.isVisible {
            window.layoutIfNeeded()
            window.center()
        }
        showWindow(nil)
        window.makeKeyAndOrderFront(nil)
    }
}
