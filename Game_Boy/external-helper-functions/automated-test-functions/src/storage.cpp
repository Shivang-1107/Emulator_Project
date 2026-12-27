#include "checks.h"
#include "emulator/emulator.h"
#include "savestate/files.h"
#include <fstream>
#include <random>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
fs::path testDirectory() {
    std::error_code error;
    auto root = fs::temp_directory_path(error);
    if (error) return {};
    std::random_device random;
    for (int i = 0; i < 8; i++) {
        auto dir = root / ("gb-test-" + std::to_string(random()));
        if (fs::create_directory(dir, error)) return dir;
    }
    return {};
}

bool checkBoot() {
    std::vector<uint8_t> rom(0x8000, 0);
    rom[0] = 0x42;
    rom[0xFF] = 0x71;
    rom[0x100] = 0x3C;
    Memory memory(rom, builtInBoot());
    CPU cpu(memory);
    memory.write(0xFF50, 0);
    if (cpu.reg.pc || memory.read(0) != 0x31 || memory.read(0xFF) != 0x50 ||
        memory.read(0x100) != 0x3C) return false;
    for (int elapsed = 0; elapsed < 1024 && memory.booting();) {
        int cycles = cpu.step();
        if (cycles <= 0) return false;
        elapsed += cycles;
    }
    memory.write(0xFF50, 0);
    if (memory.graphics().frameCount() != 0 || memory.read(0xFF47) != 0xFC ||
        memory.booting() || memory.read(0) != 0x42 || memory.read(0xFF) != 0x71 ||
        cpu.reg.pc != 0x100 || cpu.reg.sp != 0xFFFE || cpu.reg.getAF() != 0x01B0 ||
        cpu.reg.getBC() != 0x13 || cpu.reg.getDE() != 0xD8 || cpu.reg.getHL() != 0x14D) return false;
    return cpu.step() == 4 && cpu.reg.a == 2;
}

static bool checkSlots(const fs::path& root) {
    Bytes rom(0x8000);
    DemoState demo;
    bool ok = true;
    for (int pass = 0; pass < 2; pass++) {
        for (int game = 1; game <= 4; game++) {
            rom[0x4000] = game;
            Memory memory(rom);
            CPU cpu(memory);
            auto paths = stateSlots(cpu);
            if (paths.front().empty()) return false;
            for (auto& path : paths) path = root / "states" / path.parent_path().filename() / path.filename();
            for (int i = 0; i < static_cast<int>(paths.size()); i++) {
                int position = game * 10 + i;
                std::error_code error;
                if (pass == 0) {
                    ok &= !fs::exists(paths[i], error) && !error;
                    if (game == 4) continue;
                    demo.spriteX = position;
                    ok &= saveState(paths[i], cpu, demo);
                } else if (game == 4) {
                    ok &= !loadState(paths[i], cpu, demo);
                } else {
                    demo.spriteX = 0;
                    ok &= loadState(paths[i], cpu, demo) && demo.spriteX == position;
                    fs::remove(paths[i], error);
                }
            }
            std::error_code error;
            if (pass == 1) fs::remove(paths[0].parent_path(), error);
        }
    }
    std::error_code error;
    fs::remove(root / "states", error);
    fs::remove(root, error);
    return ok;
}

bool checkSaveState() {
    auto root = testDirectory();
    if (root.empty()) return false;
    auto filename = root / "sample";
    Bytes rom(0x10000);
    rom[0x147] = 0x13;
    rom[0x149] = 3;
    rom[0x8000] = 0xC9;
    Memory m(rom);
    CPU cpu(m);
    DemoState demo;
    demo.paused = true;
    demo.spriteX = 101;
    cpu.reg.pc = 0xC123;
    m.write(0, 10);
    m.write(0x2000, 2);
    m.write(0x4000, 3);
    m.write(0xA000, 0x42);
    m.write(0xFF40, 0x91);
    m.write(0xFF02, 0x81);
    m.write(0xFF26, 128);
    m.write(0xFF25, 0x11);
    m.write(0xFF12, 0xF0);
    m.write(0xFF14, 0x87);
    m.write(0xFF46, 0x40);
    m.tick(200);
    m.audio().takeSamples();
    bool ok = saveState(filename, cpu, demo);
    m.tick(70224);
    auto expected = m.audio().takeSamples();
    auto expectedPixels = m.graphics().framebuffer();
    cpu.reset();
    demo = {};
    m.write(0xA000, 0);
    m.write(0x2000, 1);
    m.write(0xFF26, 0);
    ok &= loadState(filename, cpu, demo);
    ok &= cpu.reg.pc == 0xC123 && demo.paused && demo.spriteX == 101;
    ok &= m.dmaState().bytesCopied() == 49 && m.serialPort().transferCount() == 0;
    m.tick(70224);
    ok &= m.graphics().framebuffer() == expectedPixels && m.audio().takeSamples() == expected;
    ok &= m.read(0x4000) == 0xC9 && m.read(0xA000) == 0x42;
    ok &= m.serialPort().transferCount() == 1 && m.dmaState().transferCount() == 1;
    demo.spriteX = 17;
    ok &= saveState(filename, cpu, demo);
    demo.spriteX = 60;
    ok &= loadState(filename, cpu, demo) && demo.spriteX == 17;
    std::ofstream corrupt(filename, std::ios::binary | std::ios::app);
    corrupt.put('X');
    corrupt.close();
    demo.spriteX = 90;
    ok &= !loadState(filename, cpu, demo) && demo.spriteX == 90;
    std::error_code error;
    fs::remove(filename, error);
    ok &= !loadState(filename, cpu, demo);
    return checkSlots(root) && ok;
}
