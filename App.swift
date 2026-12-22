import Cocoa
import AVFoundation
import ServiceManagement

final class App: NSObject, NSApplicationDelegate {
    private let status = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
    private let overlay = Overlay()
    private let recognizer = Recognizer()
    private let shortcut = Shortcut()
    private let settingsModel = SettingsModel()
    private lazy var settingsWindow = SettingsWindow(model: settingsModel)
    private var accessTimer: Timer?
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
        connectSettings()
        if UserDefaults.standard.bool(forKey: "welcomed") { refreshAccess() } else {
            // A menu bar app shows nothing on first launch, so open the window that explains it.
            UserDefaults.standard.set(true, forKey: "welcomed")
            UserDefaults.standard.set(true, forKey: "accessReset130")
            if autoPaste && !AXIsProcessTrusted() { resetAccess() }
            openSettings()
        }
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(cancel),
            name: NSWorkspace.willSleepNotification, object: nil)
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(cancel),
            name: NSWorkspace.sessionDidResignActiveNotification, object: nil)
    }

    /// Opening the app again from Finder or Launchpad shows its window.
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        openSettings()
        return false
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
        guard !destination.secure else { message("Şifrə sahəsi", "Başqa mətn sahəsi seç", .problem); return }
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized:
            let mic = Recorder()
            do { try mic.start() }
            catch { message("Mikrofon açılmadı", "Səs girişini yoxla", .problem); return }
            target = destination
            recorder = mic
            icon("stop.circle.fill")
            overlay.show(.listening, "Dinləyirəm")
            overlay.arm()
            let start = ProcessInfo.processInfo.systemUptime
            timer = Timer.scheduledTimer(withTimeInterval: 0.07, repeats: true) { [weak self] _ in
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

    private func message(_ title: String, _ detail: String, _ phase: Phase = .note) {
        overlay.show(phase, title, detail, brief: true)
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
        guard let samples = finish() else { icon(); message("Səs alınmadı", "Mikrofonu yoxla", .problem); return }
        busy = true
        icon("ellipsis.circle")
        overlay.show(.working, "Mətn hazırlanır…", "Bu Mac-də, internetsiz")
        queue.async {
            let result = Result { try self.recognizer.run(samples) }
            DispatchQueue.main.async {
                self.busy = false
                self.icon()
                switch result {
                case .success(let text):
                    destination.send(text, auto: self.autoPaste) { outcome in
                        switch outcome {
                        case .typed: self.overlay.show(.done, "Mətn yazıldı", "Panoda da var: ⌘V", brief: true)
                        case .copied:
                            let blocked = self.autoPaste && !AXIsProcessTrusted()
                            self.overlay.show(.done, "Mətn kopyalandı", blocked ? "⌘V bas. Avtomatik yazı üçün icazə ver"
                                              : "Yapışdırmaq üçün ⌘V bas", brief: true)
                        case .failed: self.overlay.show(.problem, "Kopyalama alınmadı", "Yenidən cəhd et", brief: true)
                        }
                        self.chime?.stop()
                        self.chime?.play()
                    }
                case .failure(SpeechError.silence): self.message("Nitq eşidilmədi", "Mikrofona yaxınlaşıb yenidən danış", .problem)
                case .failure: self.message("Səs emal olunmadı", "Tətbiqi yenidən aç", .problem)
                }
            }
        }
    }

    private func menu() {
        guard let button = status.button else { return }
        Self.buildMenu(self, recording: recorder != nil, shortcut: shortcut.enabled && shortcut.registered ? shortcut.title : nil,
                       autoPaste: autoPaste, launch: SMAppService.mainApp.status == .enabled)
            .popUp(positioning: nil, at: NSPoint(x: 0, y: button.bounds.minY - 4), in: button)
    }

    static func buildMenu(_ app: App, recording: Bool, shortcut: String?, autoPaste: Bool, launch: Bool) -> NSMenu {
        let menu = NSMenu()
        func item(_ title: String, _ symbol: String, _ action: Selector?, checked: Bool = false) {
            let entry = NSMenuItem(title: title, action: action, keyEquivalent: "")
            entry.target = app
            entry.state = checked ? .on : .off
            entry.image = NSImage(systemSymbolName: symbol, accessibilityDescription: nil)
            menu.addItem(entry)
        }
        if recording {
            item("Bitir və yaz", "checkmark", #selector(stop))
            item("Ləğv et", "xmark", #selector(cancel))
        } else {
            item(shortcut.map { "Danış  (\($0))" } ?? "Danış", "mic.fill", #selector(start))
            menu.addItem(.separator())
            item("Kursora avtomatik yaz", "character.cursor.ibeam", #selector(toggle), checked: autoPaste)
            item("Mac açılanda başlat", "power", #selector(login), checked: launch)
            menu.addItem(.separator())
            item("Ayarlar…", "gearshape", #selector(openSettings))
        }
        menu.addItem(.separator())
        item("Çıxış", "rectangle.portrait.and.arrow.right", #selector(quit))
        return menu
    }

    /// From the menu: wait for it to close, so the field under the cursor has focus again.
    @objc private func start() {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) { [weak self] in
            guard let self, self.recorder == nil, !self.busy else { return }
            self.begin()
        }
    }

    /// Builds before 1.3.0 were signed per build, so a granted Accessibility switch could stay on in
    /// System Settings while no longer applying. Clear that stale entry once and ask again.
    private func refreshAccess() {
        let key = "accessReset130"
        guard autoPaste, !AXIsProcessTrusted(), !UserDefaults.standard.bool(forKey: key) else { return }
        UserDefaults.standard.set(true, forKey: key)
        resetAccess()
        let options = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        _ = AXIsProcessTrustedWithOptions(options)
    }

    private func resetAccess() {
        let reset = Process()
        reset.executableURL = URL(fileURLWithPath: "/usr/bin/tccutil")
        reset.arguments = ["reset", "Accessibility", Bundle.main.bundleIdentifier ?? "com.itsgoyalma.stt"]
        try? reset.run()
        reset.waitUntilExit()
    }

    private func connectSettings() {
        let model = settingsModel
        model.onShortcut = { [weak self] in
            guard let self else { return }
            self.shortcut.enabled = model.enabled
            self.shortcut.modifier = model.modifier
            self.shortcut.key = model.key
            model.available = self.shortcut.apply()
            self.icon(self.recorder == nil ? "mic.fill" : "stop.circle.fill")
        }
        model.onAutoPaste = { [weak self] in self?.toggle() }
        model.onLaunch = { [weak self] in self?.login() }
        model.onMicrophone = { [weak self] in
            if AVCaptureDevice.authorizationStatus(for: .audio) == .notDetermined {
                AVCaptureDevice.requestAccess(for: .audio) { _ in DispatchQueue.main.async { self?.syncSettings() } }
            } else { self?.micSettings() }
        }
        model.onAccessibility = { [weak self] in self?.access() }
    }

    private func syncSettings() {
        let model = settingsModel
        func set<T: Equatable>(_ path: ReferenceWritableKeyPath<SettingsModel, T>, _ value: T) {
            if model[keyPath: path] != value { model[keyPath: path] = value }
        }
        set(\.enabled, shortcut.enabled)
        set(\.modifier, shortcut.modifier)
        set(\.key, shortcut.key)
        set(\.available, shortcut.registered || !shortcut.enabled)
        set(\.autoPaste, autoPaste)
        set(\.launch, SMAppService.mainApp.status == .enabled)
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized: set(\.microphone, .granted)
        case .notDetermined: set(\.microphone, .needed)
        default: set(\.microphone, .denied)
        }
        set(\.accessibility, AXIsProcessTrusted() ? .granted : .needed)
    }

    @objc private func openSettings() {
        syncSettings()
        settingsWindow.present()
        // Permissions change in System Settings, outside the app: keep the window truthful while it is open.
        accessTimer?.invalidate()
        accessTimer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] timer in
            guard let self, self.settingsWindow.window?.isVisible == true else { timer.invalidate(); return }
            self.syncSettings()
        }
    }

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
