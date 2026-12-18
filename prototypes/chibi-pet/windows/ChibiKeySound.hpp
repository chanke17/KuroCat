#pragma once

#include "../../../shared/KeySound.hpp"
#include "ChibiConfig.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace chibi {

inline keysound::Profile mapUiSoundProfile(int uiProfile) {
    switch (uiProfile) {
        case static_cast<int>(SoundUiProfile::Tactile): return keysound::Profile::Tactile; // 茶轴
        case static_cast<int>(SoundUiProfile::Clicky):  return keysound::Profile::Clicky;  // 青轴
        case static_cast<int>(SoundUiProfile::Linear):  return keysound::Profile::Linear;  // 红轴
        case static_cast<int>(SoundUiProfile::Bubble):  return keysound::Profile::Mahjong; // 气泡音
        default:                                        return keysound::Profile::Off;
    }
}

class ChibiKeySoundPlayer {
public:
    ~ChibiKeySoundPlayer() { shutdown(); }

    void configure(int uiProfile, int volume) {
        std::lock_guard<std::mutex> lock(cfgMutex_);
        bank_.setProfile(mapUiSoundProfile(uiProfile));
        gain_ = keysound::volumeGain(volume);
    }

    void keyDown(bool wide) { play(true, wide); }
    void keyUp(bool wide) { play(false, wide); }

    void preview() {
        play(true, false);
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            hasPreviewRelease_ = true;
            previewReleaseAt_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(85);
        }
        wakeAudio();
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            stop_ = true;
            hasPreviewRelease_ = false;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }

private:
    static constexpr int kChunk = 480;    // 10 ms at 48 kHz
    static constexpr int kBuffers = 6;

    void wakeAudio() {
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            if (stop_) return;
            if (!thread_.joinable()) {
                thread_ = std::thread([this] { run(); });
            }
        }
        wake_.notify_all();
    }

    void triggerPendingPreviewReleaseIfDue() {
        bool due = false;
        {
            std::lock_guard<std::mutex> lock(threadMutex_);
            if (hasPreviewRelease_ && std::chrono::steady_clock::now() >= previewReleaseAt_) {
                hasPreviewRelease_ = false;
                due = true;
            }
        }
        if (due) play(false, false);
    }

    void play(bool down, bool wide) {
        keysound::ClipPtr clip;
        float gain = 0.0f;
        {
            std::lock_guard<std::mutex> lock(cfgMutex_);
            if (bank_.profile() == keysound::Profile::Off) return;
            clip = bank_.pick(down, wide);
            gain = gain_;
        }
        if (!clip || gain <= 0.0f) return;
        mixer_.trigger(std::move(clip), gain);
        wakeAudio();
    }

    void run() {
        HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        std::vector<int16_t> pcm(static_cast<size_t>(kChunk) * kBuffers * 2u);
        WAVEHDR hdr[kBuffers] = {};

        for (;;) {
            {
                std::unique_lock<std::mutex> lock(threadMutex_);
                wake_.wait(lock, [this] { return stop_ || !mixer_.idle() || hasPreviewRelease_; });
                if (stop_) break;
            }
            triggerPendingPreviewReleaseIfDue();

            WAVEFORMATEX fmt{};
            fmt.wFormatTag = WAVE_FORMAT_PCM;
            fmt.nChannels = 2;
            fmt.nSamplesPerSec = keysound::kSampleRate;
            fmt.wBitsPerSample = 16;
            fmt.nBlockAlign = 4;
            fmt.nAvgBytesPerSec = keysound::kSampleRate * 4;

            HWAVEOUT wo = nullptr;
            if (!done || waveOutOpen(&wo, WAVE_MAPPER, &fmt, reinterpret_cast<DWORD_PTR>(done), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
                mixer_.clearVoices();
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(1500), [this] { return stop_; });
                if (stop_) break;
                continue;
            }

            bool prepOk = true;
            int preparedCount = 0;
            for (int i = 0; i < kBuffers; ++i) {
                hdr[i] = {};
                hdr[i].lpData = reinterpret_cast<LPSTR>(pcm.data() + static_cast<size_t>(i) * kChunk * 2u);
                hdr[i].dwBufferLength = kChunk * 2u * sizeof(int16_t);
                if (waveOutPrepareHeader(wo, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                    prepOk = false;
                    break;
                }
                ++preparedCount;
                hdr[i].dwFlags |= WHDR_DONE;
            }

            waveOutPause(wo);
            bool primed = false;
            int nextBuffer = 0;
            std::vector<int16_t> mono(static_cast<size_t>(kChunk));
            int silentChunks = 0;
            bool stopping = false;
            bool writeFailed = !prepOk;

            while (!writeFailed && silentChunks < 150 && !stopping) {
                triggerPendingPreviewReleaseIfDue();
                bool wrote = false;
                for (int n = 0; n < kBuffers; ++n) {
                    const int i = nextBuffer;
                    if (!(hdr[i].dwFlags & WHDR_DONE)) break;
                    nextBuffer = (nextBuffer + 1) % kBuffers;
                    silentChunks = mixer_.idle() ? (silentChunks + 1) : 0;
                    mixer_.renderS16(mono.data(), kChunk);
                    for (int j = 0; j < kChunk; ++j) {
                        const size_t idx = (static_cast<size_t>(i) * kChunk + static_cast<size_t>(j)) * 2u;
                        pcm[idx] = mono[static_cast<size_t>(j)];
                        pcm[idx + 1] = mono[static_cast<size_t>(j)];
                    }
                    hdr[i].dwFlags &= ~WHDR_DONE;
                    if (waveOutWrite(wo, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                        writeFailed = true;
                        break;
                    }
                    wrote = true;
                }
                if (!writeFailed && !primed) {
                    waveOutRestart(wo);
                    primed = true;
                }
                if (!writeFailed && !wrote) {
                    WaitForSingleObject(done, 5);
                }
                std::lock_guard<std::mutex> lock(threadMutex_);
                stopping = stop_;
            }

            waveOutReset(wo);
            for (int i = 0; i < preparedCount; ++i) {
                waveOutUnprepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
            }
            waveOutClose(wo);

            if (writeFailed) {
                mixer_.clearVoices();
                std::unique_lock<std::mutex> lock(threadMutex_);
                hasPreviewRelease_ = false;
                wake_.wait_for(lock, std::chrono::milliseconds(500), [this] { return stop_; });
                if (stop_) break;
            }
        }
        if (done) CloseHandle(done);
    }

    std::mutex cfgMutex_;
    keysound::KeySoundBank bank_;
    float gain_ = 0.0f;
    keysound::KeySoundMixer mixer_;

    std::mutex threadMutex_;
    std::condition_variable wake_;
    std::thread thread_;
    bool stop_ = false;
    bool hasPreviewRelease_ = false;
    std::chrono::steady_clock::time_point previewReleaseAt_{};
};

} // namespace chibi
