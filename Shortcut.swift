import Cocoa
import Carbon.HIToolbox

/// Global two-key shortcut (one modifier + one key) that starts and stops dictation.
/// Carbon hot keys need no Accessibility or Input Monitoring permission.
final class Shortcut {
    static let modifiers: [(name: String, flags: Int)] = [
        ("⌥ Option", optionKey), ("⌃ Control", controlKey), ("⌘ Command", cmdKey), ("⇧ Shift", shiftKey)
    ]
    static let keys: [(name: String, code: Int)] = {
        var list: [(String, Int)] = [("Space", kVK_Space), ("Return", kVK_Return), ("Tab", kVK_Tab)]
        let letters: [(String, Int)] = [
            ("A", kVK_ANSI_A), ("B", kVK_ANSI_B), ("C", kVK_ANSI_C), ("D", kVK_ANSI_D), ("E", kVK_ANSI_E),
            ("F", kVK_ANSI_F), ("G", kVK_ANSI_G), ("H", kVK_ANSI_H), ("I", kVK_ANSI_I), ("J", kVK_ANSI_J),
            ("K", kVK_ANSI_K), ("L", kVK_ANSI_L), ("M", kVK_ANSI_M), ("N", kVK_ANSI_N), ("O", kVK_ANSI_O),
            ("P", kVK_ANSI_P), ("Q", kVK_ANSI_Q), ("R", kVK_ANSI_R), ("S", kVK_ANSI_S), ("T", kVK_ANSI_T),
            ("U", kVK_ANSI_U), ("V", kVK_ANSI_V), ("W", kVK_ANSI_W), ("X", kVK_ANSI_X), ("Y", kVK_ANSI_Y),
            ("Z", kVK_ANSI_Z)]
        let digits: [(String, Int)] = [
            ("0", kVK_ANSI_0), ("1", kVK_ANSI_1), ("2", kVK_ANSI_2), ("3", kVK_ANSI_3), ("4", kVK_ANSI_4),
            ("5", kVK_ANSI_5), ("6", kVK_ANSI_6), ("7", kVK_ANSI_7), ("8", kVK_ANSI_8), ("9", kVK_ANSI_9)]
        let functions: [(String, Int)] = [
            ("F1", kVK_F1), ("F2", kVK_F2), ("F3", kVK_F3), ("F4", kVK_F4), ("F5", kVK_F5), ("F6", kVK_F6),
            ("F7", kVK_F7), ("F8", kVK_F8), ("F9", kVK_F9), ("F10", kVK_F10), ("F11", kVK_F11), ("F12", kVK_F12)]
        list += letters + digits + functions
        return list
    }()

    static let hotKeyID: UInt32 = 2
    private var hotKey: EventHotKeyRef?
    private var handler: EventHandlerRef?
    var onPress: (() -> Void)?

    var enabled: Bool {
        get { UserDefaults.standard.object(forKey: "shortcutOn") as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: "shortcutOn") }
    }
    var modifier: Int {
        get { Self.validModifier(UserDefaults.standard.object(forKey: "shortcutModifier") as? Int) }
        set { UserDefaults.standard.set(newValue, forKey: "shortcutModifier") }
    }
    var key: Int {
        get { Self.validKey(UserDefaults.standard.object(forKey: "shortcutKey") as? Int) }
        set { UserDefaults.standard.set(newValue, forKey: "shortcutKey") }
    }
    static func validModifier(_ value: Int?) -> Int {
        modifiers.contains { $0.flags == value } ? value! : optionKey
    }
    static func validKey(_ value: Int?) -> Int {
        keys.contains { $0.code == value } ? value! : kVK_Space
    }
    static func title(_ modifier: Int, _ key: Int) -> String {
        let m = modifiers.first { $0.flags == modifier }?.name ?? "⌥ Option"
        let k = keys.first { $0.code == key }?.name ?? "Space"
        return "\(m) + \(k)"
    }
    var title: String { Self.title(modifier, key) }
    var registered: Bool { hotKey != nil }

    /// Applies the saved settings. Returns false when the combination is taken.
    @discardableResult
    func apply() -> Bool {
        unregister()
        guard enabled else { return true }
        if handler == nil {
            var spec = EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed))
            InstallEventHandler(GetApplicationEventTarget(), { _, event, context in
                guard let event, let context, Shortcut.id(of: event) == Shortcut.hotKeyID else {
                    return OSStatus(eventNotHandledErr)
                }
                let shortcut = Unmanaged<Shortcut>.fromOpaque(context).takeUnretainedValue()
                DispatchQueue.main.async { shortcut.onPress?() }
                return noErr
            }, 1, &spec, Unmanaged.passUnretained(self).toOpaque(), &handler)
        }
        let id = EventHotKeyID(signature: 0x47535454, id: Self.hotKeyID)
        let status = RegisterEventHotKey(UInt32(key), UInt32(modifier), id, GetApplicationEventTarget(), 0, &hotKey)
        if status != noErr { hotKey = nil }
        return hotKey != nil
    }

    func unregister() {
        if let hotKey { UnregisterEventHotKey(hotKey) }
        hotKey = nil
    }

    static func id(of event: EventRef) -> UInt32? {
        var value = EventHotKeyID()
        let status = GetEventParameter(event, EventParamName(kEventParamDirectObject), EventParamType(typeEventHotKeyID),
                                       nil, MemoryLayout<EventHotKeyID>.size, nil, &value)
        return status == noErr ? value.id : nil
    }
}

/// «Ayarlar» window: turn the shortcut on and pick its two keys.
final class SettingsWindow: NSWindowController {
    private let shortcut: Shortcut
    private let toggle = NSButton(checkboxWithTitle: "Qısayolla başlat və bitir", target: nil, action: nil)
    private let first = NSPopUpButton()
    private let second = NSPopUpButton()
    private let state = NSTextField(labelWithString: "")
    var onChange: (() -> Void)?

    init(shortcut: Shortcut) {
        self.shortcut = shortcut
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 420, height: 214),
                              styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.title = "GöyAlma Speech to Text · Ayarlar"
        window.isReleasedWhenClosed = false
        super.init(window: window)
        build(window.contentView!)
        load()
    }
    required init?(coder: NSCoder) { nil }

    private func build(_ view: NSView) {
        let heading = NSTextField(labelWithString: "Qısayol")
        heading.font = .systemFont(ofSize: 15, weight: .semibold)
        heading.frame = NSRect(x: 24, y: 170, width: 372, height: 22)
        toggle.frame = NSRect(x: 22, y: 140, width: 372, height: 22)
        toggle.target = self
        toggle.action = #selector(changed)
        let firstLabel = NSTextField(labelWithString: "1-ci düymə")
        firstLabel.frame = NSRect(x: 24, y: 110, width: 160, height: 17)
        let secondLabel = NSTextField(labelWithString: "2-ci düymə")
        secondLabel.frame = NSRect(x: 236, y: 110, width: 160, height: 17)
        [firstLabel, secondLabel].forEach { $0.textColor = .secondaryLabelColor; $0.font = .systemFont(ofSize: 12) }
        first.frame = NSRect(x: 20, y: 78, width: 168, height: 28)
        first.addItems(withTitles: Shortcut.modifiers.map(\.name))
        let plus = NSTextField(labelWithString: "+")
        plus.font = .systemFont(ofSize: 18, weight: .medium)
        plus.alignment = .center
        plus.frame = NSRect(x: 190, y: 80, width: 40, height: 24)
        second.frame = NSRect(x: 232, y: 78, width: 168, height: 28)
        second.addItems(withTitles: Shortcut.keys.map(\.name))
        [first, second].forEach { $0.target = self; $0.action = #selector(changed) }
        state.frame = NSRect(x: 24, y: 24, width: 372, height: 40)
        state.font = .systemFont(ofSize: 12)
        state.maximumNumberOfLines = 2
        state.lineBreakMode = .byWordWrapping
        [heading, toggle, firstLabel, secondLabel, first, plus, second, state].forEach(view.addSubview)
    }

    private func load() {
        toggle.state = shortcut.enabled ? .on : .off
        first.selectItem(at: Shortcut.modifiers.firstIndex { $0.flags == shortcut.modifier } ?? 0)
        second.selectItem(at: Shortcut.keys.firstIndex { $0.code == shortcut.key } ?? 0)
        refresh(ok: shortcut.registered || !shortcut.enabled)
    }

    @objc private func changed() {
        shortcut.enabled = toggle.state == .on
        shortcut.modifier = Shortcut.modifiers[max(0, first.indexOfSelectedItem)].flags
        shortcut.key = Shortcut.keys[max(0, second.indexOfSelectedItem)].code
        refresh(ok: shortcut.apply())
        onChange?()
    }

    private func refresh(ok: Bool) {
        first.isEnabled = shortcut.enabled
        second.isEnabled = shortcut.enabled
        if !shortcut.enabled {
            state.stringValue = "Qısayol söndürülüb. Mikrofon işarəsinə sol kliklə başla."
            state.textColor = .secondaryLabelColor
        } else if ok {
            state.stringValue = "\(shortcut.title) bas: danışmağa başla. Yenidən bas və ya Space: bitir."
            state.textColor = .secondaryLabelColor
        } else {
            state.stringValue = "\(shortcut.title) başqa proqramda istifadə olunur. Başqa düymə seç."
            state.textColor = .systemRed
        }
    }

    func present() {
        load()
        NSApp.activate(ignoringOtherApps: true)
        window?.center()
        showWindow(nil)
        window?.makeKeyAndOrderFront(nil)
    }
}
