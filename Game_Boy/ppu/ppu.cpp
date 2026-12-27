#include "ppu.h"
#include <algorithm>

PPU::PPU() { pixels.fill(0xE0F8D0); }
bool PPU::enabled() const { return registers[0] & 0x80; }
int PPU::mode() const {
    if (!enabled()) return 0;
    if (line >= 144) return 1;
    if (dot < 80) return firstLine ? 0 : 2;
    return dot < transferEnd ? 3 : 0;
}
bool PPU::vramBlocked(bool write) const {
    return mode() == 3 || (!write && mode() == 2 && dot >= 76);
}
bool PPU::oamBlocked(bool write) const {
    if (mode() == 3) return true;
    if (mode() == 2) return !write || dot < 76;
    return !write && enabled() && dot >= 452 && (line < 143 || line == 153);
}
uint8_t PPU::read(uint16_t address) const {
    int index = address - 0xFF40;
    if (index == 1) return 0x80 | registers[1] | (comparison ? 4 : 0) | mode();
    if (index == 4) return static_cast<uint8_t>(ly());
    return registers[index];
}
void PPU::updateStat(Interrupts& interrupts) {
    int current = mode();
    if (enabled()) comparison = dot < 452 && ly() == registers[5];
    bool mode2 = current == 2 || (dot >= 452 && line <= 143);
    bool hblank = line < 144 && dot >= transferEnd - 4 && dot < 452;
    bool signal = enabled() && (((registers[1] & 0x40) && comparison) ||
        ((registers[1] & 0x20) && mode2) ||
        ((registers[1] & 0x10) && current == 1) ||
        ((registers[1] & 8) && hblank));
    if (signal && !statSignal) interrupts.request(Interrupt::LCDStat);
    statSignal = signal;
}
void PPU::write(uint16_t address, uint8_t value, Interrupts& interrupts) {
    int index = address - 0xFF40;
    if (index == 4) return;
    bool wasEnabled = enabled();
    if (index == 1 && wasEnabled && !(firstLine && dot < 80)) {
        registers[1] = 0x78;
        updateStat(interrupts);
    }
    registers[index] = index == 1 ? value & 0x78 : value;
    if (index == 0 && wasEnabled != enabled()) {
        dot = line = windowLine = 0;
        windowTriggered = false;
        firstLine = enabled();
        pipe = {};

        if (!enabled()) pixels.fill(0xE0F8D0);
    }
    if (enabled()) updateStat(interrupts);
}
void PPU::scanObject(int index, const std::array<uint8_t, 0xA0>& oam) {
    if (pipe.count == 10) return;
    const int row = line + 16 - oam[index * 4];
    if (row < 0 || row >= (registers[0] & 4 ? 16 : 8)) return;
    const auto x = oam[index * 4 + 1];
    int pos = pipe.count++;
    while (pos && pipe.spriteX[pos-1] > x) {
        pipe.sprites[pos] = pipe.sprites[pos-1];
        pipe.spriteX[pos] = pipe.spriteX[pos-1];
        pipe.spriteY[pos] = pipe.spriteY[pos-1];
        --pos;
    }
    pipe.sprites[pos] = static_cast<uint8_t>(index);
    pipe.spriteX[pos] = x;
    pipe.spriteY[pos] = oam[index * 4];
}

void PPU::fetchTile(const std::array<uint8_t, 0x2000>& vram) {
    auto& q = pipe;
    const int lcdc = registers[0];
    if (!q.phase && !(lcdc & 32)) q.window = false;
    const int y = q.window ? (windowLine - 1) & 255 : (line + registers[2]) & 255;
    if (!q.phase) {
        const int map = (q.window ? lcdc & 64 : lcdc & 8) ? 0x1C00 : 0x1800;
        const int column = q.window ? q.column++ : (registers[3] + q.x + 8) >> 3;
        q.tile = vram[map + (y >> 3) * 32 + (column & 31)];
    } else if (q.phase == 2 || q.phase == 4) {
        const int tile = (lcdc & 16) || q.tile >= 128 ? q.tile : q.tile + 256;
        const int base = tile * 16 + (y & 7) * 2;
        if (q.phase == 2) q.low = vram[base];
        else q.high = vram[base + 1];
    }
    if (q.phase >= 5 && !q.remaining) {
        for (int k = 0; k < 8; ++k)
            q.bg[7-k] = ((q.low >> k) & 1) | (((q.high >> k) & 1) << 1);
        q.phase = 0;
        q.remaining = 8;
    } else if (q.phase < 7) ++q.phase;
}

void PPU::shiftPixel(const std::array<uint8_t, 0x2000>& vram,
                     const std::array<uint8_t, 0xA0>& oam, int dmaWord) {
    constexpr uint32_t shades[] = {0xE0F8D0, 0x88C070, 0x346856, 0x081820};
    auto& q = pipe;
    const int control = q.control;
    const int wx = q.wx;
    const auto palettes = q.palettes;
    q.control = registers[0];
    q.wx = q.pendingWX;
    q.pendingWX = registers[11];
    q.palettes = {registers[7], registers[8], registers[9]};
    if (q.delay) {
        if (q.delay == 3) {
            q.fine = registers[3] & 7;
            q.x = -8 - q.fine;
        }
        --q.delay;
        return;
    }
    const bool aligned = !q.phase && q.remaining == 8;
    bool match = wx == q.x + 7;
    if (windowTriggered && q.windowArmed && !q.window && match && !(control & 32) && aligned)
        q.insert = true;
    if (q.lateWindow) {
        q.lateWindow = false;
        match = true;
    } else if (windowTriggered && match && !(control & 32) && (q.control & 32)) {
        q.lateWindow = true;
        match = false;
    }
    const bool early = q.x == -8 - q.fine && !wx && q.fine;
    if (windowTriggered && (q.control & 33) == 33 && (match || early)) {
        if (!q.window) {
            q.window = true;
            windowLine = (windowLine + 1) & 255;
            q.column = q.phase = q.remaining = 0;
            q.insert = false;
            if (early) return;
        } else if (aligned && q.column > 1) q.insert = true;
    }
    while (q.next < q.count) {
        const int i = q.sprites[q.next] * 4;
        const int sx = int(q.spriteX[q.next]) - 8;
        if (sx > q.x) break;
        if (sx < q.x || !(q.control & 2)) {
            ++q.next;
            q.spritePhase = 0;
            continue;
        }
        if (q.phase < 5 || !q.remaining) {
            fetchTile(vram);
            return;
        }
        ++q.spritePhase;
        if (q.spritePhase == 4 || q.spritePhase == 6) {
            const bool tall = (q.control & 4) != 0;
            const int data = dmaWord >= 0 && dmaWord < 159 ? dmaWord : i+2;
            const int flags = oam[data+1];
            const int row = ((line + 16 - q.spriteY[q.next]) ^ (flags & 64 ? 15 : 0)) & (tall ? 15 : 7);
            const int base = (oam[data] & (tall ? 254 : 255)) * 16 + row * 2;
            if (q.spritePhase == 4) q.spriteLow = vram[base];
            else {
                for (int k = 0; k < 8; ++k) {
                    const int bit = flags & 32 ? k : 7-k;
                    const int color = ((q.spriteLow >> bit) & 1) | (((vram[base+1] >> bit) & 1) << 1);
                    const int slot = (q.x + k) & 7;
                    if (color && !q.obj[slot]) {
                        q.obj[slot] = color;
                        q.flags[slot] = flags;
                    }
                }
                ++q.next;
                q.spritePhase = 0;
            }
        }
        return;
    }
    if (q.remaining) {
        const int lcdc = q.x == 0 ? control & q.control : control;
        const int bg = (lcdc & 1) && !q.insert ? q.bg[8 - q.remaining] : 0;
        if (!q.insert) --q.remaining;
        q.insert = false;
        const int slot = q.x & 7;
        if (q.x >= 0) {
            int shade = (lcdc & 1) ? (palettes[0] >> (2 * bg)) & 3 : 0;
            if ((lcdc & 2) && q.obj[slot] && (!(q.flags[slot] & 128) || !bg))
                shade = (palettes[(q.flags[slot] & 16) ? 2 : 1] >> (2 * q.obj[slot])) & 3;
            pixels[line * 160 + q.x] = shades[shade];
        }
        q.obj[slot] = 0;
        ++q.x;
    }
    fetchTile(vram);
}

void PPU::tick(int cycles, const std::array<uint8_t, 0x2000>& vram,
               const std::array<uint8_t, 0xA0>& oam, Interrupts& interrupts, int dmaWord) {
    if (!enabled()) return;
    while (cycles > 0) {
        int next = dot < 452 ? 452 : 456;
        if (line < 144) {
            if (!dot && line == registers[10]) windowTriggered = true;
            if (dot < 80) next = 80;
            else if (dot < transferEnd - 4) next = transferEnd - 4;
            else if (dot < transferEnd) next = transferEnd;
        } else if (line == 153 && dot < 4) next = 4;
        int span = std::min(cycles, next - dot);
        if (line < 144 && dot < 80 && dmaWord < 0)
            for (int i = dot / 2; i < (dot + span) / 2; ++i) scanObject(i, oam);
        if (line < 144 && dot >= 80 && pipe.x < 160)
            for (int i = 0; i < span && pipe.x < 160; i++) shiftPixel(vram, oam, dmaWord);
        dot += span;
        cycles -= span;
        if (dot < next) return;
        if (line < 144 && dot == 80) {
            pipe.delay = 7;
            pipe.remaining = 8;
            pipe.windowArmed = (registers[0] & 32) != 0;
            transferEnd = 252 + (registers[3] & 7);
            if (windowTriggered && (registers[0] & 0x21) == 0x21 && registers[11] <= 166) transferEnd += 6;
            if (pipe.count && (registers[0] & 2)) {
                int delays[22]{};
                for (int j = 0; j < pipe.count; ++j) {
                    if (pipe.spriteX[j] >= 168) continue;
                    int position = pipe.spriteX[j] + (registers[3] & 7);
                    int& penalty = delays[position / 8];
                    penalty = std::max(penalty, 5 - (position & 7));
                    transferEnd += 6;
                }
                for (int delay : delays) transferEnd += delay;
                transferEnd -= (transferEnd & 3);
            }
        }
        if (line == 143 && dot == 452) {
            frames++;
            interrupts.request(Interrupt::VBlank);
        }
        if (dot == 456) {
            pipe = {};
            dot = 0;
            line++;
            firstLine = false;

            if (line == 154) { line = 0; windowLine = 0; windowTriggered = false; }
        }
        updateStat(interrupts);
    }
}
const std::array<uint32_t, 160 * 144>& PPU::framebuffer() const { return pixels; }
unsigned int PPU::frameCount() const { return frames; }
