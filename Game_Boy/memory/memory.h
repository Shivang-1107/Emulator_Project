#ifndef MEMORY_H
#define MEMORY_H

#include "../interrupts/interrupts.h"
#include "../timer/timer.h"
#include "../ppu/ppu.h"
#include "../io/joypad.h"
#include "../io/serial.h"
#include "../io/printer.h"
#include <optional>
#include "../io/dma.h"
#include "../cartridge/banking.h"
#include "../apu/apu.h"
#include "../boot/boot.h"
#include <array>
#include <cstdint>
#include <vector>

class Memory {
    friend class StateCodec;
    private:
        Banking cartridge;
        BootImage boot{};
        bool bootMapped = false;
        bool fastBoot = false;
        std::array<uint8_t, 0x2000> vram{};

        std::array<uint8_t, 0x2000> wram{};
        std::array<uint8_t, 0xA0> oam{};
        std::array<uint8_t, 0x80> io{};
        std::array<uint8_t, 0x7F> hram{};
        Interrupts interruptController;
        Timer timer;
        PPU ppu;
        Joypad joypad;
        Serial serial;
        DMA dma;
        APU apu;
        uint8_t readMapped(uint16_t address) const;
        uint8_t readDMASource(uint16_t address) const;
    public:
        explicit Memory(const std::vector<uint8_t>& romData);
        Memory(const std::vector<uint8_t>& romData, const BootImage& image);
        bool booting() const { return bootMapped; }
        void oamAccess(uint16_t address, bool reading, bool increment = false);
        Banking& cart() { return cartridge; }
        Memory* linkPeer = nullptr;
        std::optional<Printer> printer;
        Interrupts& interrupts();
        APU& audio() { return apu; }
        Joypad& input();
        Serial& serialPort();
        const DMA& dmaState() const;
        const PPU& graphics() const;
        void tick(int cycles);
        uint8_t read(uint16_t address) const;
        void write(uint16_t address, uint8_t value);
};

#endif
