import Cocoa
import Carbon.HIToolbox

final class Overlay: NSPanel {
    private let titleLabel = NSTextField(labelWithString: "")
    private let detail = NSTextField(labelWithString: "")
    private let symbol = NSImageView()
    private var hotKey: EventHotKeyRef?
    private var handler: EventHandlerRef?
    private var dismiss: DispatchWorkItem?
    var onStop: (() -> Void)?
    override var canBecomeKey: Bool { true }

    init() {
        super.init(contentRect: NSRect(x: 0, y: 0, width: 340, height: 74),
                   styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        isOpaque = false
        backgroundColor = .clear
        hasShadow = true
        level = .statusBar
        hidesOnDeactivate = false
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .transient]
        let view = NSVisualEffectView(frame: frame)
        view.material = .hudWindow
        view.state = .active
        view.wantsLayer = true
        view.layer?.cornerRadius = 22
        view.layer?.masksToBounds = true
        view.appearance = NSAppearance(named: .darkAqua)
        contentView = view
        symbol.frame = NSRect(x: 17, y: 16, width: 42, height: 42)
        symbol.imageScaling = .scaleProportionallyUpOrDown
        titleLabel.frame = NSRect(x: 74, y: 36, width: 260, height: 24)
        titleLabel.font = .systemFont(ofSize: 16, weight: .semibold)
        detail.frame = NSRect(x: 74, y: 14, width: 260, height: 19)
        detail.font = .monospacedDigitSystemFont(ofSize: 12, weight: .medium)
        detail.textColor = .secondaryLabelColor
        [symbol, titleLabel, detail].forEach(view.addSubview)
    }

    func show(_ title: String, _ subtitle: String, _ icon: String, brief: Bool = false) {
        dismiss?.cancel()
        titleLabel.stringValue = title
        detail.stringValue = subtitle
        symbol.image = NSImage(systemSymbolName: icon, accessibilityDescription: title)
        symbol.contentTintColor = icon == "waveform" ? .systemRed : .systemTeal
        let screen = NSScreen.screens.first { $0.frame.contains(NSEvent.mouseLocation) } ?? NSScreen.main
        if let rect = screen?.visibleFrame {
            setFrameOrigin(NSPoint(x: rect.midX - 170, y: rect.maxY - 92))
        }
        orderFrontRegardless()
        if brief {
            let work = DispatchWorkItem { [weak self] in self?.orderOut(nil) }
            dismiss = work
            DispatchQueue.main.asyncAfter(deadline: .now() + 3, execute: work)
        }
    }

    func tick(_ seconds: Int, _ level: Float) {
        detail.stringValue = String(format: "%02d:%02d   ·   Space ilə bitir", seconds / 60, seconds % 60)
        symbol.alphaValue = min(1, 0.55 + CGFloat(level) * 4)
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
        symbol.alphaValue = 1
        orderOut(nil)
    }
}
