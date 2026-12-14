import AVFoundation
import CryptoKit

enum SpeechError: Error { case device, model, inference, silence }

final class Recorder {
    private let engine = AVAudioEngine()
    private let lock = NSLock()
    private var data = [Float]()
    private var failed = false
    private var peak: Float = 0
    static let seconds = 600

    var level: Float {
        lock.lock()
        defer { lock.unlock() }
        return peak
    }

    func start() throws {
        let input = engine.inputNode
        let format = input.outputFormat(forBus: 0)
        guard format.sampleRate > 0, format.channelCount > 0,
              let mono = AVAudioFormat(standardFormatWithSampleRate: 16000, channels: 1),
              let converter = AVAudioConverter(from: format, to: mono) else { throw SpeechError.device }
        input.installTap(onBus: 0, bufferSize: 2048, format: format) { [weak self] buffer, _ in
            let count = ceil(Double(buffer.frameLength) * 16000 / format.sampleRate) + 128
            guard let self, let output = AVAudioPCMBuffer(pcmFormat: mono, frameCapacity: UInt32(count)) else { return }
            var sent = false
            let status = converter.convert(to: output, error: nil) { _, flag in
                if sent { flag.pointee = .noDataNow; return nil }
                sent = true
                flag.pointee = .haveData
                return buffer
            }
            self.lock.lock()
            defer { self.lock.unlock() }
            guard status != .error, let samples = output.floatChannelData else {
                self.failed = true
                return
            }
            let size = min(Int(output.frameLength), Self.seconds * 16000 - self.data.count)
            let chunk = UnsafeBufferPointer(start: samples[0], count: size)
            self.data.append(contentsOf: chunk)
            self.peak = chunk.reduce(Float.zero) { max($0, abs($1)) }
        }
        do { try engine.start() }
        catch { input.removeTap(onBus: 0); throw error }
    }

    func finish() -> [Float]? {
        engine.stop()
        engine.inputNode.removeTap(onBus: 0)
        lock.lock()
        defer { lock.unlock() }
        return failed ? nil : data
    }
}

// Called exclusively on the inference queue.
final class Recognizer {
    private var context: OpaquePointer?
    deinit { if let context { whisper_free(context) } }

    private func load() throws -> OpaquePointer {
        if let context { return context }
        guard let url = Bundle.main.url(forResource: "model", withExtension: "bin") else { throw SpeechError.model }
        let bytes = try Data(contentsOf: url, options: .mappedIfSafe)
        let digest = SHA256.hash(data: bytes).map { String(format: "%02x", $0) }.joined()
        guard digest == "9ce5570e6b99bb5634b4aa688edc43ad7ebaf8f4b95f5f99ba911a382addd98e" else {
            throw SpeechError.model
        }
        whisper_log_set({ _, _, _ in }, nil)
        let loaded = bytes.withUnsafeBytes { raw in
            whisper_init_from_buffer_with_params(UnsafeMutableRawPointer(mutating: raw.baseAddress),
                                                 raw.count, whisper_context_default_params())
        }
        guard let loaded else { throw SpeechError.model }
        context = loaded
        return loaded
    }

    static func audible(_ pcm: [Float]) -> Bool {
        guard pcm.count >= 3200, pcm.count <= Recorder.seconds * 16000 else { return false }
        var active = 0
        for i in stride(from: 0, through: pcm.count - 320, by: 320) {
            let energy = pcm[i..<(i+320)].reduce(Float.zero) { $0 + $1 * $1 }
            if energy > 0.00288 { active += 1 }
            if active >= 5 { return true }
        }
        return false
    }

    func run(_ samples: [Float]) throws -> String {
        guard Self.audible(samples) else { throw SpeechError.silence }
        let ctx = try load()
        var options = whisper_full_default_params(WHISPER_SAMPLING_BEAM_SEARCH)
        options.beam_search.beam_size = 5
        options.print_realtime = false
        options.print_progress = false
        options.print_timestamps = false
        options.print_special = false
        options.suppress_nst = true
        options.n_threads = 6
        options.no_context = true
        options.single_segment = samples.count < 24 * 16000
        let code = "az".withCString { language in
            options.language = language
            return samples.withUnsafeBufferPointer {
                whisper_full(ctx, options, $0.baseAddress, Int32($0.count))
            }
        }
        guard code == 0 else { throw SpeechError.inference }
        var parts = [String]()
        for i in 0..<whisper_full_n_segments(ctx) {
            guard let segment = whisper_full_get_segment_text(ctx, i) else { continue }
            parts.append(String(cString: segment))
        }
        let text = parts.joined(separator: " ").split(whereSeparator: { $0.isWhitespace }).joined(separator: " ")
        guard !text.isEmpty else { throw SpeechError.silence }
        return text
    }
}
