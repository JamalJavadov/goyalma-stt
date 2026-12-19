import Cocoa
import AVFoundation
import ServiceManagement

final class App: NSObject, NSApplicationDelegate {
    private let status = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
    private let overlay = Overlay()
    private let recognizer = Recognizer()
    private let shortcut = Shortcut()
    private lazy var settingsWindow: SettingsWindow = {
        let window = SettingsWindow(shortcut: shortcut)
        window.onChange = { [weak self] in self?.icon(self?.recorder == nil ? "mic.fill" : "stop.circle.fill") }
        return window
    }()
    private let queue = DispatchQueue(label: "az.speech", qos: .userInitiated)
    private var timer: Timer?
    private var recorder: Recorder?
    private var target: Target?
    private var busy = false
    private var autoPaste: Bool { !UserDefaults.standard.bool(forKey: "copyOnly") }
    private let chime: NSSound? = Bundle.main.url(forResource: "ready", withExtension: "wav")
        .flatMap { NSSound(contentsOf: $0, byReference: true) }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)
        status.button?.target = self
        status.button?.action = #selector(click)
        status.button?.sendAction(on: [.leftMouseUp, .rightMouseUp])
        overlay.onStop = { [weak self] in self?.stop() }
        shortcut.onPress = { [weak self] in self?.hotKey() }
        shortcut.apply()
        icon()
        refreshAccess()
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(cancel),
            name: NSWorkspace.willSleepNotification, object: nil)
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(cancel),
            name: NSWorkspace.sessionDidResignActiveNotification, object: nil)
    }

    private func icon(_ name: String = "mic.fill") {
        let image = NSImage(systemSymbolName: name, accessibilityDescription: "GöyAlma Speech to Text")
        image?.isTemplate = true
        status.button?.image = image
        status.button?.contentTintColor = recorder == nil ? nil : .systemRed
        let start = shortcut.enabled && shortcut.registered ? "Sol klik və ya \(shortcut.title) — danış" : "Sol klik — danış"
        status.button?.toolTip = recorder == nil ? "GöyAlma STT · \(start), sağ klik — seçimlər" : "Space · Bitir"
    }

    private func hotKey() {
        if recorder != nil { stop() } else if !busy { begin() }
    }

    @objc private func click() {
        if NSApp.currentEvent?.type == .rightMouseUp || NSApp.currentEvent?.modifierFlags.contains(.control) == true {
            menu()
        } else if recorder != nil {
            stop()
        } else if !busy {
            begin()
        }
    }

    private func begin() {
        let destination = Target()
        guard !destination.secure else { message("Şifrə sahəsi", "Başqa mətn sahəsi seç"); return }
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized:
            let mic = Recorder()
            do { try mic.start() }
            catch { message("Mikrofon açılmadı", "Səs girişini yoxla"); return }
            target = destination
            recorder = mic
            icon("stop.circle.fill")
            overlay.show("Dinləyirəm", "00:00   ·   Space ilə bitir", "waveform")
            overlay.arm()
            let start = ProcessInfo.processInfo.systemUptime
            timer = Timer.scheduledTimer(withTimeInterval: 0.12, repeats: true) { [weak self] _ in
                guard let self, let mic = self.recorder else { return }
                let elapsed = Int(ProcessInfo.processInfo.systemUptime - start)
                self.overlay.tick(elapsed, mic.level)
                if elapsed >= Recorder.seconds { self.stop() }
            }
        case .notDetermined:
            busy = true
            AVCaptureDevice.requestAccess(for: .audio) { allowed in
                DispatchQueue.main.async {
                    self.busy = false
                    if allowed { self.begin() } else { self.micSettings() }
                }
            }
        default: micSettings()
        }
    }

    private func message(_ title: String, _ detail: String) {
        overlay.show(title, detail, "info.circle", brief: true)
    }

    @objc private func cancel() {
        guard recorder != nil else { return }
        _ = finish()
        icon()
    }

    private func finish() -> [Float]? {
        timer?.invalidate()
        timer = nil
        overlay.disarm()
        let samples = recorder?.finish()
        recorder = nil
        target = nil
        return samples
    }

    @objc private func stop() {
        guard let destination = target else { return }
        guard let samples = finish() else { icon(); message("Səs alınmadı", "Mikrofonu yoxla"); return }
        busy = true
        icon("ellipsis.circle")
        overlay.show("Mətn hazırlanır…", "Azərbaycan dili  ·  Lokal", "text.alignleft")
        queue.async {
            let result = Result { try self.recognizer.run(samples) }
            DispatchQueue.main.async {
                self.busy = false
                self.icon()
                switch result {
                case .success(let text):
                    destination.send(text, auto: self.autoPaste) { note in
                        let hint = self.autoPaste && !AXIsProcessTrusted() ? "Avtomatik yazı üçün sağ klik → Accessibility" : "GöyAlma  ·  Azərbaycan dili"
                        self.overlay.show(note, hint, "checkmark.circle", brief: true)
                        self.chime?.stop()
                        self.chime?.play()
                    }
                case .failure(SpeechError.silence): self.message("Nitq eşidilmədi", "Mikrofona yaxınlaşıb yenidən danış")
                case .failure: self.message("Səs emal olunmadı", "Modeli və tətbiqi yoxla")
                }
            }
        }
    }

    private func menu() {
        guard let button = status.button else { return }
        let menu = NSMenu()
        func item(_ title: String, _ action: Selector?, checked: Bool = false) {
            let entry = NSMenuItem(title: title, action: action, keyEquivalent: "")
            entry.target = self
            entry.state = checked ? .on : .off
            menu.addItem(entry)
        }
        item("GöyAlma  ·  Speech to Text", nil)
        if recorder != nil {
            item("Bitir və yaz", #selector(stop))
            item("Ləğv et", #selector(cancel))
        } else {
            let start = shortcut.enabled && shortcut.registered ? "Sol klik və ya \(shortcut.title) ilə başla" : "Sol kliklə başla"
            item(start + ", Space ilə bitir", nil)
            menu.addItem(.separator())
            item("Ayarlar…", #selector(openSettings))
            item("Kursora avtomatik yaz", #selector(toggle), checked: autoPaste)
            item("Accessibility icazəsi…", #selector(access))
            item("Mikrofon icazəsi…", #selector(micSettings))
            item("Mac açılanda başlat", #selector(login), checked: SMAppService.mainApp.status == .enabled)
        }
        menu.addItem(.separator())
        item("Çıxış", #selector(quit))
        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: button.bounds.minY - 4), in: button)
    }

    /// Builds before 1.3.0 were signed per build, so a granted Accessibility switch could stay on in
    /// System Settings while no longer applying. Clear that stale entry once and ask again.
    private func refreshAccess() {
        let key = "accessReset130"
        guard autoPaste, !AXIsProcessTrusted(), !UserDefaults.standard.bool(forKey: key) else { return }
        UserDefaults.standard.set(true, forKey: key)
        let reset = Process()
        reset.executableURL = URL(fileURLWithPath: "/usr/bin/tccutil")
        reset.arguments = ["reset", "Accessibility", Bundle.main.bundleIdentifier ?? "com.itsgoyalma.stt"]
        try? reset.run()
        reset.waitUntilExit()
        let options = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        _ = AXIsProcessTrustedWithOptions(options)
    }

    @objc private func openSettings() { settingsWindow.present() }

    @objc private func toggle() {
        UserDefaults.standard.set(autoPaste, forKey: "copyOnly")
        if autoPaste && !AXIsProcessTrusted() { access() }
    }
    @objc private func access() {
        let options = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        if !AXIsProcessTrustedWithOptions(options) { settings("Accessibility") }
        else { message("İcazə aktivdir", "Kursoru mətn sahəsinə qoy") }
    }
    private func settings(_ pane: String) {
        if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_" + pane) {
            NSWorkspace.shared.open(url)
        }
    }
    @objc private func micSettings() { settings("Microphone") }
    @objc private func login() {
        let service = SMAppService.mainApp
        do {
            if service.status == .enabled { try service.unregister() }
            else { try service.register() }
            if service.status == .requiresApproval { SMAppService.openSystemSettingsLoginItems() }
        } catch { SMAppService.openSystemSettingsLoginItems() }
    }
    @objc private func quit() { cancel(); NSApp.terminate(nil) }
}
