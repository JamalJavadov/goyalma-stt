import Cocoa

struct Target {
    private let app = NSWorkspace.shared.frontmostApplication
    private let field: AXUIElement?
    private let selection: CFTypeRef?
    private let window: CFTypeRef?
    private let clipboard = NSPasteboard.general.changeCount

    private static func attribute(_ element: AXUIElement, _ key: String) -> CFTypeRef? {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(element, key as CFString, &value) == .success else { return nil }
        return value
    }

    init() {
        var element: AXUIElement?
        if AXIsProcessTrusted(), let app {
            let root = AXUIElementCreateApplication(app.processIdentifier)
            if let value = Self.attribute(root, kAXFocusedUIElementAttribute),
               CFGetTypeID(value) == AXUIElementGetTypeID() {
                element = (value as! AXUIElement)
            }
        }
        field = element
        selection = element.flatMap { Self.attribute($0, kAXSelectedTextRangeAttribute) }
        window = element.flatMap { Self.attribute($0, kAXWindowAttribute) }
    }

    var secure: Bool {
        guard let field else { return false }
        return Self.attribute(field, kAXSubroleAttribute) as? String == kAXSecureTextFieldSubrole
    }

    private func unchanged() -> Bool {
        guard AXIsProcessTrusted(), let app, !app.isTerminated, app.isActive,
              let field, let selection, let window else { return false }
        let current = Target()
        guard !current.secure, let focus = current.field, let range = current.selection,
              let panel = current.window else { return false }
        return CFEqual(field, focus) && CFEqual(selection, range) && CFEqual(window, panel)
    }

    func send(_ text: String, auto: Bool) -> String {
        let board = NSPasteboard.general
        let paste = auto && clipboard == board.changeCount && unchanged()
        board.clearContents()
        guard board.setString(text, forType: .string) else { return "Kopyalama alınmadı" }
        let fallback = "Kopyalandı  ·  ⌘V"
        guard paste, let app, unchanged(), board.string(forType: .string) == text,
              let down = CGEvent(keyboardEventSource: nil, virtualKey: 9, keyDown: true),
              let up = CGEvent(keyboardEventSource: nil, virtualKey: 9, keyDown: false) else { return fallback }
        down.flags = .maskCommand
        up.flags = .maskCommand
        down.postToPid(app.processIdentifier)
        up.postToPid(app.processIdentifier)
        return "Mətn göndərildi"
    }
}
