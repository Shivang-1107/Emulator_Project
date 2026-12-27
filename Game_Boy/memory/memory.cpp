#include "memory.h"

Memory::Memory(const std::vector<uint8_t>& romData) : cartridge(romData) {}

Memory::Memory(const std::vector<uint8_t>& romData, const BootImage& image)
    : cartridge(romData), boot(image), bootMapped(true), fastBoot(image == builtInBoot()) {}

Interrupts& Memory::interrupts() { return interruptController; }

Joypad& Memory::input() { return joypad; }
Serial& Memory::serialPort() { return serial; }
const DMA& Memory::dmaState() const { return dma; }
const PPU& Memory::graphics() const { return ppu; }
void Memory::tick(int cycles) {
    if (printer) printer->tick(cycles);
    serial.advance(cycles);
    if (serial.internal()) {
        if (linkPeer) serial.tickLinked(cycles, interruptController, linkPeer->serial, linkPeer->interruptController);
        else serial.tick(cycles, interruptController, printer ? &*printer : nullptr);
    }
    while (cycles > 0) {
        int chunk = dma.active() ? 1 : cycles < 4 ? cycles : 4;
        bool before = timer.audioBit();
        timer.tick(chunk, interruptController);
        apu.tick(chunk);
        if (before && !timer.audioBit()) apu.clockFrame();
        const int busWord = dma.busWord();
        int destination = dma.tick();
        if (destination >= 0) oam[destination] = readDMASource(dma.source() + destination);
        ppu.tick(chunk, vram, oam, interruptController, busWord);
        cycles -= chunk;
    }
}

uint8_t Memory::readDMASource(uint16_t address) const {
    if (address >= 0xE000) address -= 0x2000;
    if (address >= 0x8000 && address < 0xA000) return vram[address - 0x8000];
    return readMapped(address);
}

uint8_t Memory::read(uint16_t address) const {
    if (dma.conflicts(address)) return 0xFF;
    return readMapped(address);
}

uint8_t Memory::readMapped(uint16_t address) const {
    if (bootMapped && address < 0x100) return boot[address];
    if (address == 0xFF50) return bootMapped ? 0xFE : 0xFF;
    if (address >= 0xFF10 && address <= 0xFF3F) return apu.read(address);
    if (address == 0xFF46) return dma.read();
    if (address == 0xFF00) return joypad.read();
    if (address == 0xFF01 || address == 0xFF02) return serial.read(address);
    if (address >= 0xFF40 && address <= 0xFF4B && address != 0xFF46) return ppu.read(address);
    if (address >= 0x8000 && address < 0xA000 && ppu.vramBlocked(false)) return 0xFF;
    if (address >= 0xFE00 && address < 0xFEA0 && ppu.oamBlocked(false)) return 0xFF;
    if (address >= 0xFF04 && address <= 0xFF07) return timer.read(address);
    if (address == 0xFF0F) return interruptController.readFlags();
    if (address < 0x8000) return cartridge.read(address);
    if (address < 0xA000) return vram[address - 0x8000];
    if (address < 0xC000) return cartridge.read(address);
    if (address < 0xE000) return wram[address - 0xC000];
    if (address < 0xFE00) return wram[address - 0xE000];
    if (address < 0xFEA0) return oam[address - 0xFE00];
    if (address < 0xFF00) return ppu.oamBlocked(false) ? 0xFF : 0;
    if (address < 0xFF80) return 0xFF;
    if (address < 0xFFFF) return hram[address - 0xFF80];
    return interruptController.readEnable();
}

void Memory::write(uint16_t address, uint8_t value) {
    if (address == 0xFF46) { dma.start(value); return; }
    if (dma.conflicts(address)) return;
    if (address == 0xFF50) {
        if ((value & 1) && bootMapped) {
            bootMapped = false;
            if (fastBoot) {
                timer.afterBoot();
                ppu.afterBoot();
                constexpr uint8_t registeredMark[] = {0x3C, 0x42, 0xB9, 0xA5, 0xB9, 0xA5, 0x42, 0x3C};
                for (int row = 0; row < 8; ++row) vram[0x190 + row * 2] = registeredMark[row];
                serial.align(460);
                joypad.write(0, interruptController);
                apu.write(0xFF11, 0x80);
                apu.write(0xFF12, 0xF3);
                apu.write(0xFF14, 0x80);
            }
        }
        return;
    }
    if (address >= 0xFF10 && address <= 0xFF3F) { apu.write(address, value); return; }
    if (address == 0xFF00) { joypad.write(value, interruptController); return; }
    if (address == 0xFF01 || address == 0xFF02) { serial.write(address, value); return; }
    if (address >= 0xFF40 && address <= 0xFF4B && address != 0xFF46) {
        ppu.write(address, value, interruptController);
        return;
    }
    if (address >= 0x8000 && address < 0xA000 && ppu.vramBlocked(true)) return;
    if (address >= 0xFE00 && address < 0xFEA0 && ppu.oamBlocked(true)) return;
    if (address >= 0xFF04 && address <= 0xFF07) {
        bool before = timer.audioBit();
        timer.write(address, value);
        if (before && !timer.audioBit()) apu.clockFrame();
        return;
    }
    if (address == 0xFF0F) {
        interruptController.writeFlags(value);
        return;
    }
    if (address < 0x8000) { cartridge.write(address, value); return; }
    if (address < 0xA000) {
        vram[address - 0x8000] = value;
        return;
    }
    if (address < 0xC000) { cartridge.write(address, value); return; }
    if (address < 0xE000) {
        wram[address - 0xC000] = value;
        return;
    }
    if (address < 0xFE00) {
        wram[address - 0xE000] = value;
        return;
    }
    if (address < 0xFEA0) {
        oam[address - 0xFE00] = value;
        return;
    }
    if (address < 0xFF00) return;
    if (address < 0xFF80) {
        io[address - 0xFF00] = value;
        return;
    }
    if (address < 0xFFFF) {
        hram[address - 0xFF80] = value;
        return;
    }
    interruptController.writeEnable(value);
}

void Memory::oamAccess(uint16_t address, bool reading, bool increment) {
    if ((address >> 8) != 0xFE || dma.active()) return;
    int row = ppu.scanRow();
    if (row < 0 || row > 18) return;
    int offset = (row + 1) * 8;
    for (int k = 0; k < 2; ++k) {
        int i = offset + k;
        uint8_t a = oam[i], b = oam[i - 8], c = oam[i - 4];
        if (reading && increment && row >= 3 && row < 18) {
            uint8_t d = oam[i - 16];
            oam[i - 8] = (b & (a | c | d)) | (a & c & d);
        } else oam[i] = reading ? b | (a & c) : ((a ^ c) & (b ^ c)) ^ c;
    }
    if (reading && increment && row >= 3 && row < 18) {
        for (int k = 0; k < 8; k++)
            oam[offset + k] = oam[offset - 16 + k] = oam[offset - 8 + k];
    } else for (int k = 2; k < 8; k++) oam[offset + k] = oam[offset - 8 + k];
}
