import SwiftUI
import Carbon.HIToolbox

/// What the floating panel is telling the user. Each state has its own icon and words, never colour alone.
enum Phase { case listening, working, done, note, problem }

final class OverlayModel: ObservableObject {
    static let bars = 30
    @Published var phase = Phase.note
    @Published var title = ""
    @Published var detail = ""
    @Published var seconds = 0
    @Published var levels = [CGFloat](repeating: 0, count: bars)
}

struct OverlayView: View {
    @ObservedObject var model: OverlayModel
    @Environment(\.accessibilityReduceMotion) private var still
    @Environment(\.colorSchemeContrast) private var contrast
    static let size = CGSize(width: 392, height: 76)

    var body: some View {
        HStack(spacing: 14) {
            badge
            VStack(alignment: .leading, spacing: 5) {
                Text(model.title).font(.system(size: 15, weight: .semibold)).foregroundStyle(Theme.text).lineLimit(1)
                if model.phase == .listening { wave } else {
                    Text(model.detail).font(.system(size: 12.5)).foregroundStyle(Theme.muted).lineLimit(1)
                }
            }
            Spacer(minLength: 0)
            if model.phase == .listening {
                VStack(alignment: .trailing, spacing: 5) {
                    Text(String(format: "%02d:%02d", model.seconds / 60, model.seconds % 60))
                        .font(.system(size: 14, weight: .semibold).monospacedDigit()).foregroundStyle(Theme.text)
                    HStack(spacing: 6) {
                        Keycap(title: "Space")
                        Text("bitir").font(.system(size: 12)).foregroundStyle(Theme.muted)
                    }
                }
            }
        }
        .padding(.leading, 15).padding(.trailing, 18)
        .frame(width: Self.size.width, height: Self.size.height)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous)
            .fill(LinearGradient(colors: [Theme.hex(0x13213D), Theme.base], startPoint: .top, endPoint: .bottom)))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous)
            .strokeBorder(contrast == .increased ? Theme.text : Theme.hex(0xDCEAFF, 0.2)))
        .environment(\.colorScheme, .dark)
    }

    private var tint: Color {
        switch model.phase {
        case .listening: Theme.record
        case .working, .note: Theme.sky
        case .done: Theme.good
        case .problem: Theme.bad
        }
    }

    private var badge: some View {
        ZStack {
            Circle().fill(tint.opacity(0.16))
            Circle().strokeBorder(tint.opacity(model.phase == .working ? 0.25 : 0.6), lineWidth: 1.5)
            switch model.phase {
            case .listening: Image(systemName: "mic.fill")
            case .working:
                TimelineView(.animation(paused: still)) { context in
                    Circle().inset(by: 0.75).trim(from: 0, to: 0.28)
                        .stroke(tint, style: StrokeStyle(lineWidth: 2.5, lineCap: .round))
                        .rotationEffect(.degrees(context.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 1.1) / 1.1 * 360))
                }
                Image(systemName: "text.alignleft")
            case .done: Image(systemName: "checkmark")
            case .note: Image(systemName: "info")
            case .problem: Image(systemName: "exclamationmark")
            }
        }
        .font(.system(size: 18, weight: .semibold)).foregroundStyle(tint)
        .frame(width: 46, height: 46)
    }

    /// Real microphone level, newest on the right: proof that the voice is being heard.
    private var wave: some View {
        HStack(spacing: 2.5) {
            ForEach(0..<OverlayModel.bars, id: \.self) { i in
                Capsule().fill(Theme.sky.opacity(0.45 + 0.55 * Double(i) / Double(OverlayModel.bars)))
                    .frame(width: 3, height: max(3, model.levels[i] * 22))
            }
        }
        .frame(height: 22).animation(still ? nil : .linear(duration: 0.07), value: model.levels)
        .accessibilityHidden(true)
    }
}

final class Overlay: NSPanel {
    let model = OverlayModel()
    private var hotKey: EventHotKeyRef?
    private var handler: EventHandlerRef?
    private var dismiss: DispatchWorkItem?
    var onStop: (() -> Void)?
    override var canBecomeKey: Bool { true }

    init() {
        super.init(contentRect: NSRect(origin: .zero, size: OverlayView.size),
                   styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        isOpaque = false
        backgroundColor = .clear
        hasShadow = true
        level = .statusBar
        hidesOnDeactivate = false
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .transient]
        contentView = NSHostingView(rootView: OverlayView(model: model))
    }

    func show(_ phase: Phase, _ title: String, _ detail: String = "", brief: Bool = false) {
        dismiss?.cancel()
        if phase == .listening {
            model.seconds = 0
            model.levels = [CGFloat](repeating: 0, count: OverlayModel.bars)
        }
        model.phase = phase
        model.title = title
        model.detail = detail
        let screen = NSScreen.screens.first { $0.frame.contains(NSEvent.mouseLocation) } ?? NSScreen.main
        if let rect = screen?.visibleFrame {
            setFrameOrigin(NSPoint(x: rect.midX - OverlayView.size.width / 2, y: rect.maxY - OverlayView.size.height - 16))
        }
        orderFrontRegardless()
        invalidateShadow()
        NSAccessibility.post(element: NSApp as Any, notification: .announcementRequested, userInfo: [
            .announcement: detail.isEmpty ? title : title + ". " + detail,
            .priority: NSAccessibilityPriorityLevel.high.rawValue])
        if brief {
            let work = DispatchWorkItem { [weak self] in self?.orderOut(nil) }
            dismiss = work
            DispatchQueue.main.asyncAfter(deadline: .now() + 3, execute: work)
        }
    }

    func tick(_ seconds: Int, _ level: Float) {
        if model.seconds != seconds { model.seconds = seconds }
        // Speech peaks sit around 0.02–0.5; the square root keeps quiet voices visible.
        model.levels = model.levels.dropFirst() + [min(1, CGFloat(level.squareRoot()) * 1.35)]
    }

    var spaceRegistered: Bool { hotKey != nil }

    func arm() {
        var event = EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed))
        let result = InstallEventHandler(GetApplicationEventTarget(), { _, event, context in
            guard let event, let context, Shortcut.id(of: event) == 1 else { return OSStatus(eventNotHandledErr) }
            let overlay = Unmanaged<Overlay>.fromOpaque(context).takeUnretainedValue()
            DispatchQueue.main.async { overlay.onStop?() }
            return noErr
        }, 1, &event, Unmanaged.passUnretained(self).toOpaque(), &handler)
        let id = EventHotKeyID(signature: 0x47535454, id: 1)
        if result != noErr || RegisterEventHotKey(UInt32(kVK_Space), 0, id, GetApplicationEventTarget(), 0, &hotKey) != noErr {
            makeKeyAndOrderFront(nil)
        }
    }

    override func keyDown(with event: NSEvent) {
        if event.keyCode == kVK_Space { onStop?() }
    }

    func disarm() {
        if let hotKey { UnregisterEventHotKey(hotKey) }
        if let handler { RemoveEventHandler(handler) }
        hotKey = nil
        handler = nil
        orderOut(nil)
    }
}
