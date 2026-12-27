#include "banking.h"
#include "cartridge.h"
#include "../savestate/files.h"
#include <chrono>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

Banking::Banking(const std::vector<uint8_t>& data) : rom(data) {
    int type = data.size() > 0x149 ? data[0x147] : 0;
    switch (type) {
        case 0: case 8: case 9: break;
        case 1: case 2: case 3: mapper = 1; break;
        case 5: case 6: mapper = 2; break;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: mapper = 3; break;
        case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E:
            mapper = 5;
            rumble = type >= 0x1C;
            break;
        default: throw std::runtime_error("Unsupported cartridge controller.");
    }
    clockPresent = type == 0x0F || type == 0x10;
    battery = clockPresent || type == 3 || type == 6 || type == 9 ||
              type == 0x13 || type == 0x1B || type == 0x1E;
    bool hasRam = type == 2 || type == 3 || type == 8 || type == 9 || type == 0x10 ||
                  type == 0x12 || type == 0x13 || type == 0x1A || type == 0x1B ||
                  type == 0x1D || type == 0x1E;
    if (mapper == 2) ram.resize(512);
    if (hasRam) {
        int size = getRAMSizeKB(data[0x149]);
        if (size < 0) throw std::runtime_error("Invalid cartridge RAM size.");
        ram.resize(size * 1024);
    }
    extendedMBC3 = mapper == 3 && (rom.size() > 0x200000 || ram.size() == 65536);
    if (mapper == 1 && rom.size() == 0x100000) {
        auto logo = rom.begin() + 0x104;
        multicart = std::any_of(logo, logo + 48, [](uint8_t b) { return b != 0; }) &&
            std::equal(logo, logo + 48, logo + 0x40000);
    }
    enabled = mapper == 0;
    lastUpdate = now();
}

int64_t Banking::now() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

void Banking::updateClock(int64_t time) const {
    if (time <= lastUpdate) return;
    auto elapsed = time - lastUpdate;
    lastUpdate = time;
    if (clock[4] & 0x40) return;
    int days = clock[3] + ((clock[4] & 1) << 8);
    auto total = elapsed + clock[0] + clock[1] * 60 + clock[2] * 3600 + days * 86400;
    clock[0] = total % 60;
    clock[1] = total / 60 % 60;
    clock[2] = total / 3600 % 24;
    auto day = total / 86400;
    clock[3] = day & 255;
    clock[4] = (clock[4] & 0x80) | ((day >> 8) & 1);
    if (day >= 512) clock[4] |= 0x80;
}

size_t Banking::ramOffset(uint16_t address) const {
    int selected = mapper == 1 && !mode ? 0 : upper;
    return (selected * 0x2000 + (address & 0x1FFF)) % ram.size();
}

uint8_t Banking::read(uint16_t address) const {
    if (address < 0x8000) {
        int high = mapper == 1 ? upper << (multicart ? 4 : 5) : 0;
        int selected = address < 0x4000 ? (mode ? high : 0) : ((multicart ? bank & 15 : bank) | high);
        size_t count = (rom.size() + 0x3FFF) / 0x4000;
        if (!count) return 0xFF;
        size_t offset = (selected % count) * 0x4000 + (address & 0x3FFF);
        return offset < rom.size() ? rom[offset] : 0xFF;
    }
    if (!enabled) return 0xFF;
    if (mapper == 3 && upper > (extendedMBC3 ? 7 : 3)) {
        if (!clockPresent || upper < 8 || upper > 12) return 0xFF;
        if (hasLatch) return latched[upper - 8];
        updateClock(now());
        return clock[upper - 8];
    }
    if (ram.empty()) return 0xFF;
    uint8_t value = ram[ramOffset(address)];
    return mapper == 2 ? value | 0xF0 : value;
}

void Banking::write(uint16_t address, uint8_t value) {
    if (address >= 0xA000) {
        if (!enabled) return;
        if (mapper == 3 && upper > (extendedMBC3 ? 7 : 3)) {
            if (!clockPresent || upper < 8 || upper > 12) return;
            updateClock(now());
            constexpr uint8_t masks[] = {63, 63, 31, 255, 0xC1};
            clock[upper - 8] = value & masks[upper - 8];
        } else if (!ram.empty()) {
            ram[ramOffset(address)] = mapper == 2 ? value & 15 : value;
        } else return;
        static uint64_t sequence = 0;
        writeOrder = ++sequence;
        dirty = true;
        return;
    }
    if (!mapper) return;
    if (mapper == 2) {
        if (address >= 0x4000) return;
        if (address & 0x100) bank = std::max(1, value & 15);
        else enabled = (value & 15) == 10;
    } else if (address < 0x2000) {
        enabled = (value & 15) == 10;
    } else if (address < 0x4000) {
        if (mapper != 5) bank = std::max(1, value & (mapper == 1 ? 31 : extendedMBC3 ? 255 : 127));
        else if (address < 0x3000) bank = (bank & 256) | value;
        else bank = (bank & 255) | ((value & 1) << 8);
    } else if (address < 0x6000) {
        if (mapper == 1) upper = value & 3;
        if (mapper == 3) upper = value;
        if (mapper == 5) {
            upper = value & (rumble ? 7 : 15);
            motor = rumble && (value & 8);
        }
    } else if (mapper == 1) mode = value & 1;
    else if (clockPresent) {
        if (latch == 0 && value == 1) {
            updateClock(now());
            latched = clock;
            hasLatch = true;
        }
        latch = value;
    }
}

bool Banking::saveSharedBattery(const fs::path& folder, Banking& other) {
    auto& latest = other.writeOrder > writeOrder ? other : *this;
    if (!latest.saveBattery(folder)) return false;
    dirty = other.dirty = false;
    writeOrder = other.writeOrder = 0;
    return true;
}

bool Banking::saveBattery(const fs::path& folder) {
    if (!battery || !dirty) return true;
    if (folder.empty()) return false;
    if (clockPresent) {
        updateClock(now());
        std::vector<uint8_t> data(clock.begin(), clock.end());
        for (int i = 0; i < 8; i++) data.push_back(static_cast<uint8_t>(lastUpdate >> (8 * i)));
        if (!writeAtomic(folder / "clock.rtc", data)) return false;
    }
    if (!ram.empty() && !writeAtomic(folder / "battery.sav", ram)) return false;
    dirty = false;
    writeOrder = 0;
    return true;
}

bool Banking::loadBattery(const fs::path& folder) {
    if (!battery) return true;
    if (folder.empty()) return false;
    auto read = [](const fs::path& path, auto& data) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file || file.tellg() != static_cast<std::streamoff>(data.size())) return false;
        file.seekg(0);
        return bool(file.read(reinterpret_cast<char*>(data.data()), data.size()));
    };
    std::error_code error;
    auto saved = ram;
    if (!ram.empty() && fs::exists(folder / "battery.sav", error) &&
        !read(folder / "battery.sav", saved)) return false;
    if (error) return false;
    if (clockPresent && fs::exists(folder / "clock.rtc", error)) {
        std::array<uint8_t, 13> bytes{};
        if (!read(folder / "clock.rtc", bytes)) return false;
        uint64_t stamp = 0;
        for (int i = 0; i < 8; i++) stamp |= uint64_t(bytes[5+i]) << (8*i);
        if (stamp > 253402300799ULL || (bytes[4] & 0x3E)) return false;
        lastUpdate = std::min<int64_t>(stamp, now());
        std::copy_n(bytes.begin(), 5, clock.begin());
        updateClock(now());
    }
    if (error) return false;
    ram.swap(saved);
    writeOrder = 0;
    dirty = clockPresent;
    return true;
}
