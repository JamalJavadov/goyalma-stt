#include <windows.h>
#include <bcrypt.h>
#include <whisper.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using Model = std::unique_ptr<whisper_context, decltype(&whisper_free)>;

static Model loadModel() {
    const char* digest = "9ce5570e6b99bb5634b4aa688edc43ad7ebaf8f4b95f5f99ba911a382addd98e";
    wchar_t path[32768]{};
    auto length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768) throw 1;
    auto file = std::filesystem::path(path).parent_path() / L"model.bin";
    if (std::filesystem::file_size(file) != 1624555275ULL) throw 1;
    std::ifstream stream(file, std::ios::binary);
    std::vector<unsigned char> bytes(1624555275);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) throw 1;
    UCHAR hash[32]{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, bytes.data(),
                   static_cast<ULONG>(bytes.size()), hash, sizeof hash) != 0) throw 1;
    std::string hex;
    for (auto b : hash) {
        constexpr auto digits = "0123456789abcdef";
        hex += digits[b >> 4];
        hex += digits[b & 15];
    }
    if (hex != digest) throw 1;
    auto config = whisper_context_default_params();
    config.use_gpu = false;
    whisper_log_set([](ggml_log_level, const char*, void*) {}, nullptr);
    Model result(whisper_init_from_buffer_with_params(bytes.data(), bytes.size(), config), whisper_free);
    if (!result) throw 1;
    return result;
}

bool audible(const std::vector<float>& samples) {
    if (samples.size() < 3200 || samples.size() > 16000 * 600) return false;
    int count = 0;
    for (size_t i = 0; i + 320 <= samples.size(); i += 320) {
        float e = 0;
        for (size_t j = i; j < i + 320; ++j) e += samples[j] * samples[j];
        if (e > 0.00288f && ++count >= 5) return true;
    }
    return false;
}

std::wstring recognize(const std::vector<float>& samples) {
    if (!audible(samples)) return {};
    static auto model = loadModel(); // Only the single recognition worker enters this function.
    auto p = whisper_full_default_params(WHISPER_SAMPLING_BEAM_SEARCH);
    p.beam_search.beam_size = 5;
    p.print_realtime = p.print_progress = p.print_timestamps = p.print_special = false;
    p.suppress_nst = true;
    p.language = "az";
    p.n_threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    p.no_context = true;
    p.single_segment = samples.size() < 24 * 16000;
    if (whisper_full(model.get(), p, samples.data(), static_cast<int>(samples.size()))) throw 1;
    std::string utf;
    for (int i = 0; i < whisper_full_n_segments(model.get()); ++i) {
        auto segment = whisper_full_get_segment_text(model.get(), i);
        if (!segment) continue;
        if (!utf.empty()) utf += ' ';
        utf += segment;
    }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf.c_str(), -1, nullptr, 0);
    if (!n) throw 1;
    std::wstring wide(n, 0), text;
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf.c_str(), -1, wide.data(), n);
    bool space = false;
    for (wchar_t c : wide) {
        if (c <= 32) { space = true; continue; }
        if (space && !text.empty()) text += L' ';
        text += c;
        space = false;
    }
    return text;
}
