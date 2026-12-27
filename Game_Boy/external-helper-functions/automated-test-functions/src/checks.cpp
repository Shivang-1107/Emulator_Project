#include "checks.h"
#include "emulator/emulator.h"
#include "savestate/files.h"
#include <algorithm>
#include <set>

void prepareGraphicsDemo(Memory& memory) {
    for (int tile = 0; tile < 6; tile++) {
        for (int row = 0; row < 8; row++) {
            uint8_t low = 0;
            uint8_t high = 0;
            for (int x = 0; x < 8; x++) {
                int color = tile < 4 ? tile : (tile == 4 ? ((x + row) & 1) : 3);
                if (tile == 5) {
                    color = (x == 1 || x == 6 || row == 1 || row == 6) ? 3 : 1;
                    if (x == 0 || x == 7 || row == 0 || row == 7) color = 0;
                }
                low |= (color & 1) << (7 - x);
                high |= ((color >> 1) & 1) << (7 - x);
            }
            memory.write(0x8000 + tile * 16 + row * 2, low);
            memory.write(0x8001 + tile * 16 + row * 2, high);
        }
    }
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            memory.write(0x9800 + y * 32 + x, (x / 5) % 4);
            memory.write(0x9C00 + y * 32 + x, 4);
        }
    }
    memory.write(0xFE00, 72);
    memory.write(0xFE01, 40);
    memory.write(0xFE02, 5);
    memory.write(0xFF47, 0xE4);
    memory.write(0xFF48, 0xE0);
    memory.write(0xFF49, 0xE4);
    memory.write(0xFF4A, 104);
    memory.write(0xFF4B, 7);
    memory.write(0xFF40, 0xF3);
}

bool checkGraphics(Memory& memory) {
    bool passed = (memory.read(0xFF41) & 3) == 0;
    memory.write(0xFF41, 0x20);
    passed &= (memory.read(0xFF0F) & 2) == 0;
    memory.tick(80);
    passed &= (memory.read(0xFF41) & 3) == 3;
    memory.write(0x8000, 0xFF);
    passed &= memory.read(0x8000) == 0xFF;
    memory.tick(172);
    passed &= (memory.read(0xFF41) & 3) == 0;
    passed &= memory.read(0x8000) == 0;
    memory.tick(456 * 144 - 252);
    passed &= memory.read(0xFF44) == 144 && (memory.read(0xFF0F) & 2);
    passed &= (memory.read(0xFF41) & 3) == 1;
    passed &= (memory.read(0xFF0F) & 1) != 0;
    const auto& pixels = memory.graphics().framebuffer();
    passed &= pixels[0] == 0xE0F8D0;
    passed &= pixels[40] == 0x88C070;
    passed &= pixels[80] == 0x346856;
    passed &= pixels[120] == 0x081820;
    passed &= pixels[104 * 160] == 0xE0F8D0;
    passed &= pixels[104 * 160 + 1] == 0x88C070;
    passed &= pixels[57 * 160 + 33] == 0x081820;
    passed &= pixels[58 * 160 + 34] == 0xE0F8D0;
    return passed;
}

std::vector<std::string> checkEarlierPhases() {
    std::vector<std::string> results;
    std::vector<uint8_t> rom(0x8000, 0);
    rom[0x100] = 0x3E;
    rom[0x101] = 0x42;
    rom[0x102] = 0xAF;
    rom[0x103] = 0xFB;
    rom[0x50] = 0xD9;
    Memory memory(rom);
    CPU cpu(memory);
    bool ok = cpu.step() == 8 && cpu.reg.a == 0x42;
    ok &= cpu.step() == 4 && cpu.reg.a == 0 && cpu.reg.f == CPU::FLAG_Z;
    results.push_back(ok ? "CPU: PASS" : "CPU: FAIL");
    memory.write(0x100, 0);
    memory.write(0xC000, 0x53);
    ok = memory.read(0x100) == 0x3E && memory.read(0xE000) == 0x53;
    memory.write(0xE001, 0x71);
    ok &= memory.read(0xC001) == 0x71;
    results.push_back(ok ? "Memory: PASS" : "Memory: FAIL");
    memory.write(0xFFFF, 4);
    memory.interrupts().request(Interrupt::Timer);
    cpu.step();
    ok = !cpu.interruptsEnabled();
    cpu.step();
    ok &= cpu.interruptsEnabled();
    ok &= cpu.step() == 20 && cpu.reg.pc == 0x50;
    ok &= cpu.step() == 16 && cpu.reg.pc == 0x105;
    results.push_back(ok ? "Interrupts: PASS" : "Interrupts: FAIL");
    memory.write(0xFF0F, 0);
    memory.write(0xFF04, 0);
    memory.write(0xFF05, 0xFF);
    memory.write(0xFF06, 0x42);
    memory.write(0xFF07, 5);
    memory.tick(16);
    ok = memory.read(0xFF05) == 0 && !(memory.read(0xFF0F) & 4);
    memory.tick(4);
    ok &= memory.read(0xFF05) == 0x42 && (memory.read(0xFF0F) & 4);
    results.push_back(ok ? "Timer: PASS" : "Timer: FAIL");

    Memory inputMemory(rom);
    ok = inputMemory.read(0xFF00) == 0xFF;
    for (int i = 0; i < 8; i++) {
        inputMemory.write(0xFF00, i < 4 ? 0x20 : 0x10);
        inputMemory.write(0xFF0F, 0);
        Button button = static_cast<Button>(i);
        inputMemory.input().set(button, true, inputMemory.interrupts());
        ok &= (inputMemory.read(0xFF00) & 15) == (15 & ~(1 << (i % 4)));
        ok &= (inputMemory.read(0xFF0F) & 16) != 0;
        inputMemory.write(0xFF0F, 0);
        inputMemory.input().set(button, true, inputMemory.interrupts());
        ok &= !(inputMemory.read(0xFF0F) & 16);
        inputMemory.input().set(button, false, inputMemory.interrupts());
        ok &= (inputMemory.read(0xFF00) & 15) == 15;
    }
    inputMemory.write(0xFF00, 0x30);
    inputMemory.input().set(Button::A, true, inputMemory.interrupts());
    ok &= inputMemory.read(0xFF00) == 0xFF;
    inputMemory.write(0xFF00, 0);
    inputMemory.input().set(Button::Left, true, inputMemory.interrupts());
    ok &= inputMemory.read(0xFF00) == 0xCC;
    inputMemory.input().set(Button::A, false, inputMemory.interrupts());
    inputMemory.input().set(Button::Left, false, inputMemory.interrupts());
    CPU sleeper(inputMemory);
    sleeper.reg.pc = 0xC000;
    inputMemory.write(0xC000, 0x10);
    sleeper.step();
    ok &= sleeper.isStopped() && sleeper.step() == 0;
    inputMemory.input().set(Button::Start, true, inputMemory.interrupts());
    ok &= sleeper.step() == 4 && !sleeper.isStopped();
    results.push_back(ok ? "Joypad / STOP: PASS" : "Joypad / STOP: FAIL");

    Memory serialMemory(rom);
    serialMemory.write(0xFF01, 0xA5);
    serialMemory.write(0xFF02, 0x81);
    serialMemory.tick(4095);
    ok = (serialMemory.read(0xFF02) & 0x80) && !(serialMemory.read(0xFF0F) & 8);
    serialMemory.tick(1);
    ok &= serialMemory.read(0xFF01) == 0xFF && serialMemory.read(0xFF02) == 0x7F;
    ok &= (serialMemory.read(0xFF0F) & 8) && serialMemory.serialPort().transferCount() == 1;
    serialMemory.write(0xFF0F, 0);
    serialMemory.write(0xFF01, 0);
    serialMemory.write(0xFF02, 0x80);
    serialMemory.tick(8192);
    ok &= serialMemory.read(0xFF01) == 0 && (serialMemory.read(0xFF02) & 0x80);
    for (int i = 7; i >= 0; i--) serialMemory.serialPort().externalClock((0x3C >> i) & 1, serialMemory.interrupts());
    ok &= serialMemory.read(0xFF01) == 0x3C && (serialMemory.read(0xFF0F) & 8);
    serialMemory.write(0xFF0F, 0);
    serialMemory.write(0xFF02, 0x81);
    serialMemory.tick(512);
    serialMemory.write(0xFF02, 0);
    serialMemory.tick(8192);
    ok &= !(serialMemory.read(0xFF0F) & 8) && serialMemory.serialPort().transferCount() == 2;
    results.push_back(ok ? "Serial: PASS" : "Serial: FAIL");
    return results;
}
bool checkDMA() {
    std::vector<uint8_t> rom(0x8000, 0);
    for (int i = 0; i < 160; i++) rom[0x1200 + i] = static_cast<uint8_t>(i ^ 0xA5);
    Memory memory(rom);
    for (int i = 0; i < 160; i++) {
        memory.write(0xC000 + i, static_cast<uint8_t>(i + 1));
        memory.write(0xD000 + i, static_cast<uint8_t>(i ^ 0x55));
    }
    memory.write(0xFF80, 0);
    memory.write(0xFFFF, 0);
    memory.write(0xFF46, 0xC0);
    bool ok = memory.dmaState().active() && memory.read(0xC000) == 1;
    memory.tick(5);
    ok &= memory.read(0xC000) == 0xFF;
    ok &= memory.read(0x100) == 0xFF && memory.read(0xFE00) == 0xFF;
    memory.write(0xC000, 0xEE);
    memory.write(0xFE00, 0xEE);
    memory.write(0xFFFF, 0xFF);
    ok &= memory.read(0xFFFF) == 0xFF;
    memory.write(0xFFFF, 0);
    memory.write(0xFFFE, 0x53);
    ok &= memory.read(0xFFFE) == 0x53;
    memory.tick(2);
    ok &= memory.dmaState().bytesCopied() == 0;
    CPU cpu(memory);
    cpu.reg.pc = 0xFF80;
    ok &= cpu.step() == 4 && cpu.reg.pc == 0xFF81;
    ok &= memory.dmaState().bytesCopied() == 1;
    memory.tick(632);
    ok &= memory.dmaState().active() && memory.dmaState().bytesCopied() == 159;
    memory.tick(1);
    ok &= !memory.dmaState().active() && memory.dmaState().transferCount() == 1;
    memory.tick(1);
    ok &= memory.read(0xFF46) == 0xC0 && memory.read(0xFFFF) == 0;
    ok &= memory.read(0xC000) == 1 && memory.read(0xFF04) == 2;
    for (int i = 0; i < 160; i++) ok &= memory.read(0xFE00 + i) == static_cast<uint8_t>(i + 1);
    memory.write(0xFF46, 0xC0);
    memory.tick(100);
    memory.write(0xFF46, 0xD0);
    ok &= memory.dmaState().bytesCopied() == 0;
    memory.tick(648);
    for (int i = 0; i < 160; i++) ok &= memory.read(0xFE00 + i) == static_cast<uint8_t>(i ^ 0x55);
    ok &= memory.dmaState().transferCount() == 2;
    memory.write(0xFF46, 0x12);
    memory.tick(648);
    for (int i = 0; i < 160; i++) ok &= memory.read(0xFE00 + i) == rom[0x1200 + i];
    for (int i = 0; i < 160; i++) memory.write(0x8000 + i, 0x67);
    memory.write(0xFF40, 0x80);
    memory.tick(80);
    memory.write(0xFF46, 0x80);
    memory.tick(648);
    for (int i = 0; i < 160; i++) ok &= memory.read(0xFE00 + i) == 0x67;
    return ok;
}
bool checkBanking() {
    bool ok = true;
    for (int type : {3, 6, 0x13, 0x1B}) {
        std::vector<uint8_t> rom(128 * 0x4000, 0);
        for (int bank = 0; bank < 128; bank++) rom[bank * 0x4000] = static_cast<uint8_t>(bank);
        rom[0x147] = type;
        rom[0x149] = 3;
        Memory memory(rom);
        ok &= memory.read(0x4000) == 1 && memory.read(0xA000) == 0xFF;
        memory.write(0x2100, 2);
        ok &= memory.read(0x4000) == 2;
        memory.write(0xFF46, 0x40);
        memory.tick(648);
        ok &= memory.read(0xFE00) == 2;
        memory.write(0x0000, 0x0A);
        memory.write(0xA000, 5);
        ok &= memory.read(0xA000) == (type == 6 ? 0xF5 : 5);
        if (type != 6) {
            memory.write(0x6000, 1);
            memory.write(0x4000, 1);
            memory.write(0xA000, 9);
            memory.write(0x4000, 0);
            ok &= memory.read(0xA000) == 5;
            memory.write(0x4000, 1);
            ok &= memory.read(0xA000) == 9;
            if (type == 3) ok &= memory.read(0) == 32 && memory.read(0x4000) == 34;
        }
        memory.write(0, 0);
        memory.write(0xA000, 0);
        ok &= memory.read(0xA000) == 0xFF;
        memory.write(0, 10);
        ok &= memory.read(0xA000) == (type == 6 ? 0xF5 : 9);
    }
    return ok;
}
bool checkAudio() {
    Memory m(std::vector<uint8_t>(0x8000, 0));
    bool ok = m.read(0xFF26) == 0x70;
    m.write(0xFF30, 0xAB);
    m.write(0xFF12, 0xF0);
    ok &= m.read(0xFF12) == 0;
    m.write(0xFF26, 0x80);
    m.write(0xFF24, 0x77);
    m.write(0xFF25, 0x10);
    m.write(0xFF11, 0x80);
    m.write(0xFF12, 0xF0);
    m.write(0xFF13, 0);
    m.write(0xFF14, 0x87);
    ok &= (m.read(0xFF26) & 1) != 0;
    m.tick(41944);
    auto samples = m.audio().takeSamples();
    bool positive = false, negative = false;
    ok &= samples.size() == 960;
    for (size_t i = 0; i + 1 < samples.size(); i += 2) { positive |= samples[i] > 0; negative |= samples[i] < 0; ok &= samples[i + 1] == 0; }
    ok &= positive && negative;
    m.write(0xFF12, 0);
    ok &= !(m.read(0xFF26) & 1);
    m.tick(6 * 8192 - 41944);
    for (int c = 1; c < 4; c++) {
        int base = 0xFF10 + c * 5;
        m.write(base + 1, c == 2 ? 255 : 63);
        m.write(base + 2, c == 2 ? 0x20 : 0xF0);
        if (c == 2) m.write(base, 128);
        m.write(base + 4, 0xC0);
        ok &= (m.read(0xFF26) & (1 << c)) != 0;
        m.tick(16384);
        ok &= !(m.read(0xFF26) & (1 << c));
    }
    m.write(0xFF26, 0);
    ok &= m.read(0xFF26) == 0x70 && m.read(0xFF30) == 0xAB;
    return ok;
}

std::vector<std::string> runChecks() {
    Memory memory(std::vector<uint8_t>(0x8000, 0));
    prepareGraphicsDemo(memory);
    bool passed = checkGraphics(memory);
    auto checks = checkEarlierPhases();
    checks.push_back(checkDMA() ? "DMA: PASS" : "DMA: FAIL");
    checks.push_back(checkBanking() ? "Banking: PASS" : "Banking: FAIL");
    checks.push_back(checkAudio() ? "Audio: PASS" : "Audio: FAIL");
    checks.push_back(checkSaveState() ? "State: PASS" : "State: FAIL");
    checks.push_back(checkBoot() ? "Boot: PASS" : "Boot: FAIL");
    checks.push_back(passed ? "Graphics: PASS" : "Graphics: FAIL");
    checks.push_back(hardwareChecks() ? "Link, RTC and battery: PASS" : "Link, RTC and battery: FAIL");
    return checks;
}

bool checkGameROMs() {
    namespace fs = std::filesystem;
    std::set<fs::path> seen;
    Memory memory({});
    CPU cpu(memory);
    try {
        for (const auto& file : fs::directory_iterator("roms")) {
            if (file.path().extension() != ".gb") continue;
            startGame(file.path(), cpu, memory, builtInBoot(), false);
            DemoState state;
            bool rendered = false;
            for (int i = 0; i < 240; i++) {
                if (i == 120 || i == 126)
                    memory.input().set(Button::Start, i == 120, memory.interrupts());
                runGameFrame(cpu, state.frame);
                memory.audio().takeSamples();
                if (cpu.isLocked()) return false;
                const auto& pixels = memory.graphics().framebuffer();
                rendered |= !memory.booting() && std::any_of(pixels.begin(), pixels.end(),
                    [&](uint32_t pixel) { return pixel != pixels.front(); });
            }
            if (!rendered || memory.booting() || memory.graphics().frameCount() < 50) return false;
            for (const auto& slot : stateSlots(cpu)) {
                if (!seen.insert(slot).second) return false;
                auto root = testDirectory();
                if (root.empty()) return false;
                auto temp = root / "test.gbstate";
                auto frame = memory.graphics().frameCount();
                auto pc = cpu.reg.pc;
                bool ok = saveState(temp, cpu, state);
                runGameFrame(cpu, state.frame);
                ok = ok && loadState(temp, cpu, state) && cpu.reg.pc == pc &&
                    memory.graphics().frameCount() == frame;
                fs::remove(temp);
                fs::remove(root);
                if (!ok) return false;
                runGameFrame(cpu, state.frame);
            }
        }
    } catch (const std::exception&) {
        return false;
    }
    return !seen.empty();
}
