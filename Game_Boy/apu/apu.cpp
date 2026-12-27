#include "apu.h"
#include <algorithm>

int APU::period(int c) const {
    if (c == 3) { int code = r[0x12] & 7; return (code ? code * 16 : 8) << (r[0x12] >> 4); }
    int base = c * 5;
    return (2048 - (r[base + 3] | ((r[base + 4] & 7) << 8))) * (c == 2 ? 2 : 4);
}
bool APU::dac(int c) const { return c == 2 ? (r[10] & 128) != 0 : (r[c * 5 + 2] & 0xF8) != 0; }
uint8_t APU::read(uint16_t address) const {
    int i = address - 0xFF10;
    if (i == 22) { int v = power ? 0xF0 : 0x70; for (int c = 0; c < 4; c++) if (ch[c].on) v |= 1 << c; return v; }
    const uint8_t masks[] = {0x80,0x3F,0,0xFF,0xBF,0xFF,0x3F,0,0xFF,0xBF,0x7F,0xFF,0x9F,0xFF,0xBF,0xFF,0xFF,0,0,0xBF,0,0};
    if (i >= 32) {
        if (ch[2].on) return waveAccess ? r[32 + ch[2].phase / 2] : 0xFF;
        return r[i];
    }
    return i < 22 ? r[i] | masks[i] : 0xFF;
}
void APU::write(uint16_t address, uint8_t value) {
    int i = address - 0xFF10;
    if (i >= 32) {
        if (!ch[2].on) r[i] = value;
        else if (waveAccess) r[32 + ch[2].phase / 2] = value;
        return;
    }
    if (i == 22) {
        power = (value & 128) != 0;
        if (!power) { for (int n = 0; n < 23; n++) r[n] = 0; for (auto& channel : ch) {
            int length = channel.length;
            channel = {};
            channel.length = length;
        }
        sweepEnabled = subtracted = false;
        sequencer = frame = 0; }
        return;
    }
    if (i > 21) return;
    if (!power) {
        if (i % 5 != 1 || i > 16) return;
        if (i != 11) value &= 63;
    }
    if (i == 0 && subtracted && !(value & 8)) ch[0].on = false;
    int previous = r[i];
    if (i == 2 || i == 7 || i == 17) {
        auto& channel = ch[i / 5];
        if (channel.on) {
            int volume = channel.volume;
            if (!(previous & 7)) volume++;
            else if (!(previous & 8)) volume += 2;
            if ((previous ^ value) & 8) volume = 16 - volume;
            channel.volume = volume & 15;
        }
    }
    r[i] = value;
    for (int c = 0; c < 4; c++) {
        int base = c * 5;
        if (i == base + 1) ch[c].length = c == 2 ? 256 - value : 64 - (value & 63);
        if (!dac(c)) ch[c].on = false;
        if (i != base + 4) continue;
        bool extra = (frame & 1) && (value & 64);
        if (extra && !(previous & 64) && ch[c].length && --ch[c].length == 0) ch[c].on = false;
        if (value & 128) {
            auto& channel = ch[c];
            if (c == 2 && channel.on && channel.timer == 2) {
                int next = ((channel.phase + 1) & 31) / 2;
                if (next < 4) r[32] = r[32 + next];
                else std::copy_n(r.begin() + 32 + (next & ~3), 4, r.begin() + 32);
            }
            channel.on = dac(c);
            if (!channel.length) channel.length = (c == 2 ? 256 : 64) - extra;
            channel.timer = period(c);
            if (c == 2) {
                channel.phase = waveAccess = 0;
                channel.timer += 6;
            }
            channel.volume = r[base + 2] >> 4;
            channel.envelope = r[base + 2] & 7;
            if (c == 3) lfsr = 0x7FFF;
            if (c == 0) {
                sweepEnabled = (r[0] & 0x77) != 0;
                subtracted = (r[0] & 7) && (r[0] & 8);
                shadow = r[3] | ((r[4] & 7) << 8); sweepClock = (r[0] >> 4) & 7; if (!sweepClock) sweepClock = 8; if ((r[0] & 7) && !(r[0] & 8) && shadow + (shadow >> (r[0] & 7)) > 2047) channel.on = false; }
        }
    }
}
void APU::clockFrame() {
    if (!power) return;
    for (int c = 0; c < 4; c++) {
        auto& channel = ch[c]; int base = c * 5;
        if (!(frame & 1) && (r[base + 4] & 64) && channel.length && --channel.length == 0) channel.on = false;
        if (frame == 7 && c != 2 && (r[base + 2] & 7) && --channel.envelope <= 0) {
            channel.envelope = r[base + 2] & 7;
            int v = channel.volume + ((r[base + 2] & 8) ? 1 : -1);
            if (v >= 0 && v <= 15) channel.volume = v;
        }
    }
    if ((frame == 2 || frame == 6) && --sweepClock <= 0) {
        sweepClock = (r[0] >> 4) & 7; if (!sweepClock) sweepClock = 8;
        int shift = r[0] & 7;
        if (sweepEnabled && ((r[0] >> 4) & 7)) {
            if (r[0] & 8) subtracted = true;
            int next = shadow + ((r[0] & 8) ? -(shadow >> shift) : shadow >> shift);
            if (next > 2047) ch[0].on = false;
            else if (shift) { shadow = next; r[3] = next & 255; r[4] = (r[4] & 0xF8) | (next >> 8); if (!(r[0] & 8) && next + (next >> shift) > 2047) ch[0].on = false; }
        }
    }
    frame = (frame + 1) & 7;
}
int APU::level(int c) const {
    const auto& channel = ch[c];
    if (c < 2) {
        constexpr int duties[] = {0x80, 0x81, 0xE1, 0x7E};
        int duty = duties[r[c * 5 + 1] >> 6];
        return (duty >> channel.phase) & 1 ? channel.volume : -channel.volume;
    }
    if (c == 2) {
        int shift = (r[12] >> 5) & 3;
        int b = waveBuffer;
        int nibble = channel.phase & 1 ? b & 15 : b >> 4;
        return shift ? (nibble * 2 - 15) >> (shift - 1) : 0;
    }
    return (lfsr & 1) ? -channel.volume : channel.volume;
}

void APU::mix(int cycles) {
    int left = 0, right = 0;
    for (int c = 0; c < 4; c++) {
        if (!ch[c].on) continue;
        int value = level(c);
        if (r[21] & (1 << c)) right += value;
        if (r[21] & (16 << c)) left += value;
    }
    leftSum += left * (((r[20] >> 4) & 7) + 1) * cycles;
    rightSum += right * ((r[20] & 7) + 1) * cycles;
    ticks += cycles;
    sampleClock += 48000 * cycles;
    if (sampleClock < 4194304) return;
    sampleClock -= 4194304;
    auto emit = [&](int sum, int& dc) {
        int value = sum * 32 / ticks;
        dc += (value * 256 - dc) / 256;
        if (samples.size() < 96000) samples.push_back(static_cast<int16_t>(value - dc / 256));
    };
    emit(leftSum, leftDC);
    emit(rightSum, rightDC);
    ticks = leftSum = rightSum = 0;
}

void APU::tick(int cycles) {
    while (cycles > 0) {
        int span = std::min(cycles, (4194304 - sampleClock + 47999) / 48000);
        for (auto& channel : ch) if (channel.on) span = std::min(span, channel.timer);
        mix(span);
        cycles -= span;
        waveAccess = std::max(0, waveAccess - span);
        for (int c = 0; c < 4; c++) {
            auto& channel = ch[c];
            if (!channel.on) continue;
            channel.timer -= span;
            if (channel.timer) continue;
            channel.timer = period(c);
            channel.phase = (channel.phase + 1) % (c == 2 ? 32 : 8);
            if (c == 2) {
                waveBuffer = r[32 + channel.phase / 2];
                waveAccess = 2;
            }
            if (c == 3 && (r[18] >> 4) < 14) {
                int bit = (lfsr ^ (lfsr >> 1)) & 1;
                lfsr = (lfsr >> 1) | (bit << 14);
                if (r[18] & 8) lfsr = (lfsr & ~64) | (bit << 6);
            }
        }
    }
}
std::vector<int16_t> APU::takeSamples() { std::vector<int16_t> result; result.swap(samples); return result; }
