import SwiftUI

/// `--preview <state>`: shows one real window with sample values for screenshots and design review.
/// `--preview <state> <file.png>` writes it at 3x and quits. Reads no settings, registers no shortcut and opens no microphone. Prints the window number.
@MainActor func preview(_ state: String, _ file: String?) {
    let app = NSApplication.shared
    app.setActivationPolicy(.accessory)
    var window: NSWindow
    var keep: [Any] = []
    if state.hasPrefix("window") {
        let model = SettingsModel()
        if state == "window-first" { model.microphone = .needed; model.accessibility = .needed }
        if state == "window-conflict" { model.available = false }
        if state == "window-off" { model.enabled = false; model.autoPaste = false }
        if state == "window-launch" { model.launch = true }
        let controller = SettingsWindow(model: model)
        controller.present()
        window = controller.window!
        keep += [controller, model]
    } else if state.hasPrefix("menu") {
        let owner = App()
        let menu = App.buildMenu(owner, recording: state == "menu-recording", shortcut: "⌥ Option + Space", autoPaste: true, launch: false)
        menu.appearance = NSAppearance(named: .darkAqua)
        menu.autoenablesItems = false
        // A plain backdrop, so the translucent menu shows nothing from the desktop behind it.
        let backdrop = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 420, height: 320), styleMask: .borderless, backing: .buffered, defer: false)
        backdrop.backgroundColor = NSColor(Theme.base)
        backdrop.center()
        backdrop.orderFrontRegardless()
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
            let screen = NSScreen.screens[0].frame.height, f = backdrop.frame
            print("\(Int(f.minX)),\(Int(screen - f.maxY)),\(Int(f.width)),\(Int(f.height))"); fflush(stdout)
            DispatchQueue.global().asyncAfter(deadline: .now() + 1.2) { exit(0) }
            menu.popUp(positioning: nil, at: NSPoint(x: f.minX + 70, y: f.maxY - 50), in: nil)
        }
        app.run()
        return
    } else {
        let overlay = Overlay()
        switch state {
        case "working": overlay.show(.working, "Mətn hazırlanır…", "Bu Mac-də, internetsiz")
        case "done": overlay.show(.done, "Mətn yazıldı", "Panoda da var: ⌘V")
        case "copied": overlay.show(.done, "Mətn kopyalandı", "Yapışdırmaq üçün ⌘V bas")
        case "silent": overlay.show(.problem, "Nitq eşidilmədi", "Mikrofona yaxınlaşıb yenidən danış")
        case "secure": overlay.show(.problem, "Şifrə sahəsi", "Başqa mətn sahəsi seç")
        default:
            overlay.show(.listening, "Dinləyirəm")
            for i in 0..<OverlayModel.bars {
                let x = Float(i)
                overlay.tick(12, abs(sin(x * 0.55) * cos(x * 0.21)) * 0.42 + 0.01)
            }
        }
        window = overlay
        keep.append(overlay)
    }
    if let file {
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) {
            SettingsView.picture = true
            let renderer: () -> CGImage? = {
                if let overlay = window as? Overlay {
                    let picture = ImageRenderer(content: OverlayView(model: overlay.model)); picture.scale = 3
                    return picture.cgImage
                }
                let model = keep.compactMap { $0 as? SettingsModel }.first!
                let lights = HStack(spacing: 8) {
                    ForEach([0xFF5F57, 0xFEBC2E, 0x4A5470] as [UInt32], id: \.self) { Circle().fill(Theme.hex($0)).frame(width: 12, height: 12) }
                }.padding(12)
                let shape = RoundedRectangle(cornerRadius: 12, style: .continuous)
                let picture = ImageRenderer(content: SettingsView(model: model).overlay(alignment: .topLeading) { lights }
                    .clipShape(shape).overlay(shape.strokeBorder(Theme.hex(0xDCEAFF, 0.2))))
                picture.scale = 3
                return picture.cgImage
            }
            try! NSBitmapImageRep(cgImage: renderer()!).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: file))
            exit(0)
        }
    }
    DispatchQueue.main.asyncAfter(deadline: .now() + 1) { print(window.windowNumber); fflush(stdout) }
    withExtendedLifetime(keep) { app.run() }
}
