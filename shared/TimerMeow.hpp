#pragma once

#include "KeySound.hpp"
#include <string_view>

namespace keysound {

// tuberatanka's CC0 cat meow (Freesound 110011), resampled to mono 16-bit PCM at 16 kHz.
inline ClipPtr timerMeowClip() {
    static const ClipPtr clip = [] {
        constexpr char encoded[] =
#include "TimerMeow.inc"
        ;
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::vector<uint8_t> wav;
        wav.reserve(sizeof(encoded) * 3 / 4);
        uint32_t bits = 0;
        int count = 0;
        for (char c : std::string_view(encoded)) {
            const auto index = alphabet.find(c);
            if (index == std::string_view::npos) break;
            bits = (bits << 6) | static_cast<uint32_t>(index);
            count += 6;
            if (count >= 8) {
                count -= 8;
                wav.push_back(static_cast<uint8_t>(bits >> count));
            }
        }
        constexpr size_t headerSize = 44;  // PCM WAV written with a standard RIFF header.
        constexpr int sourceRate = 16000;
        constexpr int steps = kSampleRate / sourceRate;
        static_assert(kSampleRate % sourceRate == 0);
        auto result = std::make_shared<Clip>();
        if (wav.size() < headerSize + 2) return result;
        const auto sample = [&wav](size_t offset) -> float {
            const int bits = wav[offset] | (wav[offset + 1] << 8);
            return (bits < 32768 ? bits : bits - 65536) / 32768.0f;
        };
        result->samples.reserve((wav.size() - headerSize) / 2 * steps);
        for (size_t i = headerSize; i + 1 < wav.size(); i += 2) {
            const float first = sample(i);
            const float last = i + 3 < wav.size() ? sample(i + 2) : 0;
            for (int j = 0; j < steps; ++j) {
                result->samples.push_back(first + (last - first) * j / steps);
            }
        }
        return result;
    }();
    return clip;
}

} // namespace keysound
