import Cocoa
import AVFoundation

func smokeTest() throws {
    precondition(!Recognizer.audible([]))
    precondition(!Recognizer.audible([Float](repeating: 0, count: 16000)))
    precondition(!Recognizer.audible([Float](repeating: 1, count: 200)))
    precondition(Recognizer.audible([Float](repeating: 0.04, count: 16000)))
    print("Audio boundaries OK")
    if CommandLine.arguments.count == 3 {
        let file = try AVAudioFile(forReading: URL(fileURLWithPath: CommandLine.arguments[2]))
        guard file.processingFormat.sampleRate == 16000, file.processingFormat.channelCount == 1,
              file.length > 0, file.length <= Recorder.seconds * 16000,
              let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: UInt32(file.length))
        else { throw SpeechError.device }
        try file.read(into: buffer)
        let pcm = Array(UnsafeBufferPointer(start: buffer.floatChannelData![0], count: Int(buffer.frameLength)))
        print(try Recognizer().run(pcm))
    }
}

if CommandLine.arguments.dropFirst().first == "--test-ui" {
    _ = NSApplication.shared
    let overlay = Overlay()
    overlay.arm()
    print("Space registered:", overlay.spaceRegistered)
    overlay.disarm()
    precondition(!overlay.spaceRegistered)
    let shortcut = Shortcut()
    print("Shortcut \(shortcut.title) registered:", shortcut.apply())
    shortcut.unregister()
    print("Accessibility:", AXIsProcessTrusted())
    print("Microphone:", AVCaptureDevice.authorizationStatus(for: .audio).rawValue)
} else if CommandLine.arguments.count == 3, CommandLine.arguments[1] == "--snapshot-settings" {
    _ = NSApplication.shared
    let shortcut = Shortcut()
    shortcut.apply()
    let view = SettingsWindow(shortcut: shortcut).window!.contentView!
    view.appearance = NSAppearance(named: .aqua)
    let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
    view.cacheDisplay(in: view.bounds, to: rep)
    try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: CommandLine.arguments[2]))
} else if CommandLine.arguments.dropFirst().first == "--test" {
    do { try smokeTest() } catch { print("Failed:", error); exit(1) }
} else {
    let application = NSApplication.shared
    let delegate = App()
    application.delegate = delegate
    application.run()
}
