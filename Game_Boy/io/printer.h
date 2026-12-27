#pragma once
#include <cstdint>
#include <vector>

class Printer {
    friend class StateCodec;
    using Bytes = std::vector<uint8_t>;
    Bytes packet, tiles;
    std::vector<uint32_t> page;
    uint8_t response = 0, input = 0, status = 0;
    int bit = 0, idle = 0, busy = 0;
    unsigned prints = 0;
    bool ready = false;
    void receive(uint8_t value);
    bool appendData(int size);
    void execute(int size);
    void render(uint8_t margins, uint8_t palette, uint8_t exposure);
public:
    bool clock(bool outgoing);
    void tick(int cycles);
    unsigned count() const { return prints; }
    bool printing() const { return busy != 0; }
    const std::vector<uint32_t>& pixels() const { return page; }
    static Printer selfTest();
};
