#include "checks.h"
#include "emulator/emulator.h"
#include <chrono>
#include <iostream>
#include <string>

static int testROM(const std::string& mode, const std::filesystem::path& path, bool dump = false,
                   const std::string& expected = {}) {
    Memory m({});
    CPU cpu(m);
    startGame(path, cpu, m, builtInBoot(), false);
    if (mode=="--oam-log-wrap") std::cout << "OAM test harness wraps the diagnostic output at the end of cartridge RAM.\n";
    auto start = std::chrono::steady_clock::now();
    unsigned carry = 0;
    if (mode == "--verify-slots") {
        DemoState state;
        unsigned verified = 0;
        for (auto& slot : stateSlots(cpu)) {
            if (!std::filesystem::exists(slot)) continue;
            if (!loadState(slot, cpu, state)) return 1;
            runGameFrame(cpu, state.frame);
            if (cpu.isLocked()) return 1;
            verified++;
        }
        std::cout << "Existing slots verified (read only): " << verified << "\n";
        return verified ? 0 : 1;
    }
    if (mode == "--benchmark" || (mode == "--acid" || mode == "--pixels")) {
        int count = (mode == "--acid" || mode == "--pixels") ? 90 : 600;
        if (mode == "--pixels") {
            for (int elapsed = 0; ; ) {
                if (!m.booting() && m.read(cpu.reg.pc) == 0x40) break;
                int step = cpu.step();
                if (step <= 0 || elapsed > 70224 * 240) return 1;
                elapsed += step;
            }
            count = 0;
        }
        for (int i = 0; i < count; i++) {
            runGameFrame(cpu, carry);
            if (cpu.isLocked()) return 1;
            m.audio().consume();
        }
        if (mode == "--benchmark") {
            double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            std::cout << count / seconds << " frames/s, " << count * 70224.0 / 4194304 / seconds << "x real time\n";
            return m.graphics().frameCount() > 0 ? 0 : 1;
        }
        uint32_t hash = 2166136261u;
        if (dump) std::cout << "P2\n160 144\n255\n";
        for (auto pixel : m.graphics().framebuffer()) {
            int shade = pixel == 0xE0F8D0 ? 255 : pixel == 0x88C070 ? 170 : pixel == 0x346856 ? 85 : 0;
            if (dump) std::cout << shade << '\n';
            hash = (hash ^ shade) * 16777619u;
        }
        if (dump) return std::cout ? 0 : 1;
        if (mode == "--pixels") {
            std::cout << hash << "\n";
            if (expected.empty() || expected == std::to_string(hash)) return 0;
            std::cerr << "Expected frame hash " << expected << "\n";
            return 1;
        }
        std::cout << "DMG reference 448695198, rendered " << hash << "\n";
        return hash == 448695198 ? 0 : 1;
    }
    std::string log;
    bool busy = false;
    int limit = mode == "--mooneye" ? 1800 : 3600;
    for (int frame = 0; frame < limit; frame++) {
        while (carry < 70224) {
            const auto& r = cpu.reg;
            if (mode == "--mooneye") {
                if (m.read(r.pc) == 0x40) {
                    if (r.getBC() == 0x0305 && r.getDE() == 0x080D && r.getHL() == 0x1522) return 0;
                    if (r.getBC() == 0x4242 && r.getDE() == 0x4242 && r.getHL() == 0x4242) {
                        for (int a = 0xFF80; a < 0xFF90; a++) std::cout << std::hex << int(m.read(a)) << " ";
                        return 1;
                    }
                }
            } else {
                bool sending = m.serialPort().internal();
                if (sending && !busy) {
                    log += char(m.serialPort().read(0xFF01));
                    if (log.find("Passed") != std::string::npos) return 0;
                    if (log.find("Failed") != std::string::npos) {
                        std::cout << log << "\n";
                        return 1;
                    }
                }
                busy = sending;
            }
            if (mode == "--oam-log-wrap" && r.pc==0xC3E7 && m.read(0xD884)==0xBF && m.read(0xD883)==0xFF) {
                m.write(0xD884,0xA0);
                m.write(0xD883,4);
            }
            int cycles = cpu.step();
            if (cycles <= 0) { std::cout << "Stopped at " << std::hex << r.pc << "\n"; return 1; }
            carry += cycles;
        }
        carry -= 70224;
        m.audio().consume();
        if ((mode == "--blargg" || mode == "--oam-log-wrap") && m.read(0xA001) == 0xDE && m.read(0xA002) == 0xB0 &&
            m.read(0xA003) == 0x61 && m.read(0xA000) < 128) {
            for (int i = 0xA004; i < 0xC000 && m.read(i); i++) std::cout << char(m.read(i));
            return m.read(0xA000) ? 1 : 0;
        }
    }
    std::cout << "Timeout PC=" << std::hex << cpu.reg.pc << " " << log << "\n";
    return 1;
}

int main(int argc, char** argv) try {
    if (argc == 1) {
        int errors = 0;
        for (auto& check : runChecks()) {
            std::cout << check << "\n";
            if (check.find("FAIL") != std::string::npos) errors++;
        }
        return errors ? 1 : 0;
    }
    std::string mode(argv[1]);
    if (mode == "--migration") return migrationChecks() ? 0 : 1;
    if (mode == "--tempo") return tempoChecks() ? 0 : 1;
    if (mode == "--advanced") return advancedChecks() ? 0 : 1;
    if (mode == "--printer") return printerChecks() ? 0 : 1;
    if (mode == "--display-bus") return displayBusChecks() ? 0 : 1;
    if (argc == 4 && mode == "--pixels")
        return testROM(mode, std::filesystem::u8path(argv[2]), false, argv[3]);
    if (argc == 3 && (mode == "--dump-pixels" || mode == "--dump-acid"))
        return testROM(mode == "--dump-acid" ? "--acid" : "--pixels", std::filesystem::u8path(argv[2]), true);
    if (mode == "--check-roms") return checkGameROMs() ? 0 : 1;
    if (argc == 3 && (mode == "--oam-log-wrap" || mode == "--verify-slots" || mode == "--mooneye" || mode == "--blargg" ||
                      mode == "--benchmark" || (mode == "--acid" || mode == "--pixels")))
        return testROM(mode, std::filesystem::u8path(argv[2]));
    std::cerr << "Usage: GameBoyTests [--check-roms | --verify-slots/--benchmark/--blargg/--mooneye/--acid/--pixels/--dump-pixels/--dump-acid/--oam-log-wrap ROM]\n";
    return 2;
} catch (const std::exception& error) {
    std::cerr << error.what() << "\n";
    return 2;
}
