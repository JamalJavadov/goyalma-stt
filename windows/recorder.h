#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <atomic>
#include <cstdlib>
#include <vector>
#include <mutex>

class Recorder {
    struct Block {
        WAVEHDR header{};
        short pcm[1600]{};
        bool returned = false;
    };
    HWAVEIN input = nullptr;
    std::array<Block, 8> blocks{};
    std::vector<float> audio;
    std::mutex gate;
    bool running = false;
    bool failed = false;

    static void CALLBACK ready(HWAVEIN, UINT event, DWORD_PTR instance, DWORD_PTR data, DWORD_PTR) {
        if (event != WIM_DATA) return;
        auto& self = *reinterpret_cast<Recorder*>(instance);
        auto& h = *reinterpret_cast<WAVEHDR*>(data);
        std::lock_guard lock(self.gate);
        auto* pcm = reinterpret_cast<const short*>(h.lpData);
        auto count = std::min(h.dwBytesRecorded, h.dwBufferLength) / sizeof(short);
        int loudest = 0;
        for (size_t i = 0; i < count; ++i) loudest = std::max(loudest, std::abs(static_cast<int>(pcm[i])));
        self.peak = loudest / 32768.0f;
        for (size_t i = 0; i < count && self.audio.size() < 16000 * 600; ++i)
            self.audio.push_back(pcm[i] / 32768.0f);
        // Never call waveIn functions from this callback.
        if (self.running) self.blocks[h.dwUser].returned = true;
        if (self.running) PostMessageW(self.window, WM_APP + 3, 0, 0);
    }
    HWND window = nullptr;
    std::atomic<float> peak{0};
public:
    float level() const { return peak; }

    bool start(HWND owner) {
        window = owner;
        failed = false;
        peak = 0;
        audio.clear();
        audio.reserve(16000 * 600);
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0};
        if (waveInOpen(&input, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(ready),
                       reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION)) return false;
        for (auto& b : blocks) {
            b.returned = false;
            b.header = {};
            b.header.dwUser = &b - blocks.data();
            b.header.lpData = reinterpret_cast<char*>(b.pcm);
            b.header.dwBufferLength = sizeof b.pcm;
            if (waveInPrepareHeader(input, &b.header, sizeof b.header) ||
                waveInAddBuffer(input, &b.header, sizeof b.header)) { finish(); return false; }
        }
        { std::lock_guard lock(gate); running = true; }
        if (!waveInStart(input)) return true;
        finish();
        return false;
    }

    bool refill() {
        if (!input) return true;
        for (auto& b : blocks) {
            bool done;
            { std::lock_guard lock(gate); done = b.returned; b.returned = false; }
            if (done && waveInAddBuffer(input, &b.header, sizeof b.header)) failed = true;
        }
        return !failed;
    }

    std::vector<float> finish() {
        if (!input) return {};
        { std::lock_guard lock(gate); running = false; }
        waveInReset(input);
        for (auto& b : blocks)
            if (b.header.dwFlags & WHDR_PREPARED) waveInUnprepareHeader(input, &b.header, sizeof b.header);
        waveInClose(input);
        input = nullptr;
        std::lock_guard lock(gate);
        if (failed) audio.clear();
        return std::move(audio);
    }
};
