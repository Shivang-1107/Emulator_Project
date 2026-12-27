#include "checks.h"
#include "emulator/emulator.h"
#include "savestate/files.h"
#include "cartridge/cartridge.h"
#include <fstream>
#include <memory>

namespace fs = std::filesystem;

static bool linkCheck() {
    std::vector<uint8_t> rom(32768);
    rom[256] = 0x18;
    rom[257] = 0xFE;
    Memory a(rom), b(rom);
    CPU first(a), second(b);
    a.linkPeer = &b;
    b.linkPeer = &a;
    unsigned x = 0, y = 0;
    for (int pass = 0; pass < 2; pass++) {
        a.write(0xFF0F, 0);
        b.write(0xFF0F, 0);
        a.write(0xFF01, 0x43);
        b.write(0xFF01, 0xA7);
        a.write(0xFF02, pass ? 0x80 : 0x81);
        b.write(0xFF02, pass ? 0x81 : 0x80);
        runLinkedFrame(first, x, second, y);
        if (a.read(0xFF01) != 0xA7 || b.read(0xFF01) != 0x43 ||
            !(a.read(0xFF0F) & 8) || !(b.read(0xFF0F) & 8)) return false;
    }
    return a.serialPort().transferCount() == 2 && b.serialPort().transferCount() == 2;
}

static bool batteryCheck(const fs::path& folder) {
    std::vector<uint8_t> rom(32768);
    rom[0x147] = 0x10;
    rom[0x149] = 2;
    Memory memory(rom);
    CPU cpu(memory);
    DemoState state;
    auto& cart = memory.cart();
    if (!cart.hasClock() || !cart.loadBattery(folder)) return false;
    cart.write(0, 10);
    cart.write(0xA100, 0x24);
    if (!saveState(folder / "snapshot", cpu, state)) return false;
    cart.write(0xA100, 0x55);
    if (!cart.saveBattery(folder) || !loadState(folder / "snapshot", cpu, state) ||
        cart.read(0xA100) != 0x24 || !cart.saveBattery(folder)) return false;
    auto writeClock = [&](uint8_t flags) {
        std::vector<uint8_t> bytes{59, 59, 23, 255, flags};
        auto last = Banking::now() - 4;
        for (int i = 0; i < 8; i++) bytes.push_back(static_cast<uint8_t>(last >> (8 * i)));
        return writeAtomic(folder / "clock.rtc", bytes);
    };
    if (!writeClock(1)) return false;
    Banking next(rom);
    if (!next.loadBattery(folder)) return false;
    next.write(0, 10);
    if (next.read(0xA100) != 0x55) return false;
    next.write(0x4000, 12);
    if (next.read(0xA000) != 0x80) return false;
    next.write(0x4000, 11);
    if (next.read(0xA000) != 0) return false;
    if (!writeClock(0x41) || !next.loadBattery(folder)) return false;
    next.write(0x4000, 8);
    next.write(0x6000, 0);
    next.write(0x6000, 1);
    next.write(0xA000, 9);
    if (next.read(0xA000) != 59) return false;
    next.write(0x6000, 0);
    next.write(0x6000, 1);
    if (next.read(0xA000) != 9 || !next.saveBattery(folder)) return false;
    if (!writeAtomic(folder / "battery.sav", {0, 1}) || next.loadBattery(folder)) return false;
    rom[0x147] = 0x13;
    Banking noClock(rom);
    noClock.write(0, 10);
    noClock.write(0x4000, 8);
    return !noClock.hasClock() && noClock.read(0xA000) == 0xFF;
}

static bool cartridgeCheck(const fs::path& root) {
    std::vector<uint8_t> rom(32768);
    auto file = root / "cartridge.gb";
    auto rejects = [&]() {
        if (!writeAtomic(file, rom)) return false;
        try {
            Banking cart(loadROM(file));
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    if (!rejects()) return false;
    rom[0x143] = 0xC0;
    rom[0x14D] = calculateChecksum(rom);
    if (!rejects()) return false;
    rom[0x143] = 0;
    rom[0x147] = 0xFF;
    rom[0x14D] = calculateChecksum(rom);
    if (!rejects()) return false;
    rom[0x147] = 0x1E;
    rom[0x149] = 3;
    Banking cart(rom);
    cart.write(0, 10);
    cart.write(0x4000, 9);
    cart.write(0xA000, 22);
    if (!cart.rumbling()) return false;
    cart.write(0x4000, 1);
    return !cart.rumbling() && cart.read(0xA000) == 22;
}

static bool pixelCheck(const fs::path& root) {
    Memory m(std::vector<uint8_t>(32768));
    CPU cpu(m);
    DemoState state;
    m.write(0xFF47,0);
    m.write(0xFF40,0x91);
    m.tick(160);
    m.write(0xFF47,3);
    if (!saveState(root/"midline",cpu,state)) return false;
    m.tick(112);
    auto pixels=m.graphics().framebuffer();
    if (pixels[10]!=0xE0F8D0 || pixels[130]!=0x081820) return false;
    m.tick(70224);
    if (!loadState(root/"midline",cpu,state)) return false;
    m.tick(112);
    if (m.graphics().framebuffer()!=pixels) return false;
    m.write(0xFF40,0);
    m.write(0x8000,0x80);
    m.write(0xFF47,0xE4);
    m.write(0xFF4B,7);
    m.write(0xFF40,0x91);
    m.tick(90);
    if (!saveState(root/"midline",cpu,state)) return false;
    m.tick(200);
    pixels=m.graphics().framebuffer();
    if (pixels[0]!=0x88C070 || pixels[1]!=0xE0F8D0 || pixels[8]!=pixels[0]) return false;
    if (!loadState(root/"midline",cpu,state)) return false;
    m.tick(200);
    return m.graphics().framebuffer()==pixels;
}

bool hardwareChecks() {
    auto folder = testDirectory();
    if (folder.empty()) return false;
    bool passed = pixelCheck(folder) && linkCheck() && batteryCheck(folder) && cartridgeCheck(folder);
    std::error_code error;
    for (auto name : {"midline", "clock.rtc", "battery.sav", "snapshot", "cartridge.gb"}) fs::remove(folder / name, error);
    fs::remove(folder, error);
    return passed && !error;
}
