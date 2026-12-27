#pragma once
#include <array>
#include <vector>
#include <cstdint>

class APU {
    friend class StateCodec;
    std::array<uint8_t, 48> r{};
    struct Channel { bool on = false; int timer = 1, phase = 0, length = 0, volume = 0, envelope = 0; };
    std::array<Channel, 4> ch{};
    bool power = false;
    int sequencer = 0, frame = 0, sampleClock = 0, lfsr = 0x7FFF;
    int sweepClock = 0, shadow = 0;
    std::vector<int16_t> samples;
    int period(int c) const;
    bool dac(int c) const;
    int waveAccess = 0;
    uint8_t waveBuffer = 0;
    bool sweepEnabled = false, subtracted = false;
    int leftSum = 0, rightSum = 0, ticks = 0;
    int leftDC = 0, rightDC = 0;
    int level(int c) const;
    void mix(int cycles);
public:
    void clockFrame();
    uint8_t read(uint16_t address) const;
    void write(uint16_t address, uint8_t value);
    void tick(int cycles);
    const std::vector<int16_t>& buffer() const { return samples; }
    void consume() { samples.clear(); }
    std::vector<int16_t> takeSamples();
};
