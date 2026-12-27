#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

class Banking {
    friend class StateCodec;
    std::vector<uint8_t> rom, ram;
    int mapper = 0, bank = 1, upper = 0, mode = 0;
    bool multicart = false, extendedMBC3 = false;
    uint64_t writeOrder = 0;
    bool enabled = false, rumble = false, motor = false;
    bool battery = false, clockPresent = false, dirty = false;
    mutable std::array<uint8_t, 5> clock{};
    std::array<uint8_t, 5> latched{};
    mutable int64_t lastUpdate = 0;
    uint8_t latch = 0xFF;
    bool hasLatch = false;
    size_t ramOffset(uint16_t address) const;
    void updateClock(int64_t now) const;
public:
    explicit Banking(const std::vector<uint8_t>& data);
    uint8_t read(uint16_t address) const;
    void write(uint16_t address, uint8_t value);
    static int64_t now();
    bool saveSharedBattery(const std::filesystem::path& folder, Banking& other);
    bool loadBattery(const std::filesystem::path& folder);
    bool saveBattery(const std::filesystem::path& folder);
    bool rumbling() const { return motor; }
    bool hasClock() const { return clockPresent; }
};
