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
