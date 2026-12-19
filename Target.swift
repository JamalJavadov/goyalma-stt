import Cocoa

/// Where dictation started: the frontmost app and, when Accessibility exposes it, its focused field.
struct Target {
    private let app = NSWorkspace.shared.frontmostApplication
    private let field: AXUIElement?

    private static func attribute(_ element: AXUIElement, _ key: String) -> CFTypeRef? {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(element, key as CFString, &value) == .success else { return nil }
        return value
    }

    private static func focused(_ app: NSRunningApplication?) -> AXUIElement? {
        guard AXIsProcessTrusted(), let app else { return nil }
        let root = AXUIElementCreateApplication(app.processIdentifier)
        // Chromium and Electron build their accessibility tree only when asked to.
        AXUIElementSetAttributeValue(root, "AXManualAccessibility" as CFString, kCFBooleanTrue)
        guard let value = attribute(root, kAXFocusedUIElementAttribute),
              CFGetTypeID(value) == AXUIElementGetTypeID() else { return nil }
        return (value as! AXUIElement)
    }

    init() { field = Self.focused(app) }

    var secure: Bool {
        guard let field else { return false }
        return Self.attribute(field, kAXSubroleAttribute) as? String == kAXSecureTextFieldSubrole
    }

    /// The same app is still in front and, where both reads succeed, the same field has focus.
    /// Apps that expose no focused element (many Chromium, Electron and Java views) still get the paste.
    private func unchanged() -> Bool {
        guard let app, !app.isTerminated,
              NSWorkspace.shared.frontmostApplication?.processIdentifier == app.processIdentifier else { return false }
        let now = Target()
        if now.secure { return false }
        if let field, let focus = now.field, !CFEqual(field, focus) {
            // Some apps return a fresh wrapper for the same field; compare its role and window too.
            let window = { (e: AXUIElement) in Self.attribute(e, kAXWindowAttribute) }
            let role = { (e: AXUIElement) in Self.attribute(e, kAXRoleAttribute) as? String }
            guard let a = window(field), let b = window(focus), CFEqual(a, b), role(field) == role(focus) else { return false }
        }
        return true
    }

    private static var modifiersHeld: Bool {
        !CGEventSource.flagsState(.combinedSessionState)
            .intersection([.maskCommand, .maskAlternate, .maskControl, .maskShift, .maskSecondaryFn]).isEmpty
    }

    /// Copies the text, then pastes it with ⌘V into the field that had focus. Calls back with a status line.
    func send(_ text: String, auto: Bool, done: @escaping (String) -> Void) {
        let board = NSPasteboard.general
        board.clearContents()
        guard board.setString(text, forType: .string) else { done("Kopyalama alınmadı"); return }
        let copied = "Kopyalandı  ·  ⌘V"
        guard auto else { done(copied); return }
        guard AXIsProcessTrusted() else { done(copied); return }
        let deadline = Date().addingTimeInterval(1.5)
        func attempt() {
            // Wait until the keys of the stop shortcut are released, or ⌥ would turn ⌘V into ⌥⌘V.
            if Self.modifiersHeld && Date() < deadline {
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.05, execute: attempt)
                return
            }
            guard unchanged(), board.string(forType: .string) == text else { done(copied); return }
            let source = CGEventSource(stateID: .combinedSessionState)
            source?.localEventsSuppressionInterval = 0
            guard let down = CGEvent(keyboardEventSource: source, virtualKey: 9, keyDown: true),
                  let up = CGEvent(keyboardEventSource: source, virtualKey: 9, keyDown: false) else { done(copied); return }
            down.flags = .maskCommand
            up.flags = .maskCommand
            down.post(tap: .cghidEventTap)
            up.post(tap: .cghidEventTap)
            done("Mətn yazıldı")
        }
        // Give the pasteboard a moment so the target app reads the new text.
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.08, execute: attempt)
    }
}
