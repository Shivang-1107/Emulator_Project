#pragma once
#include <windows.h>
#include "speed.h"
#include <mmsystem.h>
#include <array>
#include <vector>
#include <cstdint>
#include <algorithm>

class AudioOutput {
    Tempo tempo;
    PlaybackRate rate;
    HWAVEOUT device = nullptr;
    struct Buffer { WAVEHDR header{}; std::array<int16_t, 4096> data{}; };
    std::array<Buffer, 4> buffers{};
    bool priming = true;
    bool failed = false;

    size_t queued() const {
        size_t count = 0;
        for (const auto& buffer : buffers)
            if (buffer.header.dwFlags & WHDR_INQUEUE) count++;
        return count;
    }
public:
    AudioOutput() {
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
        if (waveOutOpen(&device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) device = nullptr;
    }
    bool ready() const { return device && !failed; }
    bool full() const { return ready() && queued() == buffers.size(); }
    bool needsAudio() const { return ready() && queued() < 3; }
    void clear() {
        tempo.reset();
        rate.reset();
        if (device) waveOutReset(device);
        priming = true;
    }
    void play(const std::vector<int16_t>& samples, int volume, int speed) {
        double measured = rate.measure(speed);
        const auto& data = tempo.process(samples,queued() >= 2 ? speed : measured);
        if (!ready() || data.empty() || data.size() > 4096) return;
        if (queued() == 0) {
            priming = true;
            if (waveOutPause(device) != MMSYSERR_NOERROR) {
                failed = true;
                return;
            }
        }
        for (auto& b : buffers) if (!(b.header.dwFlags & WHDR_PREPARED) || (b.header.dwFlags & WHDR_DONE)) {
            if (b.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(device, &b.header, sizeof(WAVEHDR));
            std::transform(data.begin(), data.end(), b.data.begin(),
                [volume](int16_t value) { return static_cast<int16_t>(value * volume / 100); });
            b.header = {}; b.header.lpData = reinterpret_cast<LPSTR>(b.data.data()); b.header.dwBufferLength = static_cast<DWORD>(data.size() * 2);
            if (waveOutPrepareHeader(device, &b.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR ||
                waveOutWrite(device, &b.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                failed = true;
                clear();
                return;
            }
            if (priming && queued() >= 3) {
                priming = false;
                if (waveOutRestart(device) != MMSYSERR_NOERROR) {
                    failed = true;
                    clear();
                }
            }
            return;
        }
    }
    ~AudioOutput() {
        if (!device) return;
        clear();
        for (auto& b : buffers) if (b.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(device, &b.header, sizeof(WAVEHDR));
        waveOutClose(device);
    }
};
