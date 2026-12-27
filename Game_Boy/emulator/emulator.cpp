#include "emulator.h"
#include "../cartridge/cartridge.h"
#include <memory>
#include <stdexcept>

SaveSlots startGame(const std::filesystem::path& path, CPU& cpu, Memory& memory,
                    const BootImage& boot, bool persistent) {
    auto next = std::make_unique<Memory>(loadROM(path), boot);
    CPU preview(*next);
    auto slots = stateSlots(preview);
    if (persistent && !next->cart().loadBattery(slots[0].parent_path()))
        throw std::runtime_error("Cannot read battery save or clock. Check the game's states folder.");
    memory = std::move(*next);
    cpu.reset();
    return slots;
}

void runGameFrame(CPU& cpu, unsigned& carry) {
    while (carry < 70224) {
        int cycles = cpu.step();
        if (cycles <= 0) {
            carry = 0;
            return;
        }
        carry += cycles;
    }
    carry -= 70224;
}

void runLinkedFrame(CPU& a, unsigned& first, CPU& b, unsigned& second) {
    while (first < 70224 || second < 70224) {
        bool left = first <= second;
        int cycles = (left ? a : b).step();
        (left ? first : second) += cycles > 0 ? cycles : 4;
    }
    first -= 70224;
    second -= 70224;
}
