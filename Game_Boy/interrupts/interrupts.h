#ifndef INTERRUPTS_H
#define INTERRUPTS_H

#include <cstdint>

enum class Interrupt : uint8_t {
    VBlank = 0,
    LCDStat = 1,
    Timer = 2,
    Serial = 3,
    Joypad = 4
};

class Interrupts {
    friend class StateCodec;
    private:
        uint8_t enable = 0;
        uint8_t flags = 0;
    public:
        uint8_t readEnable() const;
        void writeEnable(uint8_t value);
        uint8_t readFlags() const;
        void writeFlags(uint8_t value);
        void request(Interrupt interrupt);
        void acknowledge(Interrupt interrupt);
        uint8_t pending() const;
};

#endif
