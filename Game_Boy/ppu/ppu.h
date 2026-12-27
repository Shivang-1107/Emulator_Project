#ifndef PPU_H
#define PPU_H
#include <array>
#include <cstdint>
#include "../interrupts/interrupts.h"

class PPU {
    friend class StateCodec;
    std::array<uint8_t, 12> registers{};
    std::array<uint32_t, 160 * 144> pixels{};
    int transferEnd = 252;
    bool windowTriggered = false;
    bool firstLine = false;
    bool comparison = false;
    int ly() const {
        if (line == 153 && dot >= 4) return 0;
        return line + (dot >= 452);
    }
    int dot = 0;
    int line = 0;
    int windowLine = 0;
    bool statSignal = false;
    unsigned int frames = 0;
    void updateStat(Interrupts& interrupts);
    struct Pipeline {
        std::array<uint8_t, 8> bg{}, obj{}, flags{};
        std::array<uint8_t, 10> sprites{};
        std::array<uint8_t, 10> spriteX{}, spriteY{};
        int x = 0, remaining = 0, delay = 0, count = 0, next = 0;
        bool window = false;
        int phase = 0, spritePhase = 0;
        uint8_t tile = 0, low = 0, high = 0, spriteLow = 0;
        uint8_t control = 0, wx = 0, pendingWX = 0, column = 0, fine = 0;
        std::array<uint8_t, 3> palettes{};
        bool insert = false, lateWindow = false, windowArmed = false;
    } pipe;
    void scanObject(int index, const std::array<uint8_t, 0xA0>& oam);
    void fetchTile(const std::array<uint8_t, 0x2000>& vram);
    void shiftPixel(const std::array<uint8_t, 0x2000>& vram,
                    const std::array<uint8_t, 0xA0>& oam, int dmaWord);
public:
    int scanRow() const { return mode() == 2 ? dot / 4 : -1; }
    PPU();
    void afterBoot() { firstLine = false; line = 153; dot = 308; }
    bool enabled() const;
    bool vramBlocked(bool write) const;
    bool oamBlocked(bool write) const;
    int mode() const;
    uint8_t read(uint16_t address) const;
    void write(uint16_t address, uint8_t value, Interrupts& interrupts);
    void tick(int cycles, const std::array<uint8_t, 0x2000>& vram,
              const std::array<uint8_t, 0xA0>& oam, Interrupts& interrupts, int dmaWord = -1);
    const std::array<uint32_t, 160 * 144>& framebuffer() const;
    unsigned int frameCount() const;
};
#endif
