#ifndef TIMER_H
#define TIMER_H

#include <cstdint>
#include "../interrupts/interrupts.h"

class Timer {
    friend class StateCodec;
    private:
        uint16_t divider = 0;
        uint8_t tima = 0;
        uint8_t tma = 0;
        uint8_t tac = 0;
        int reloadDelay = 0;
        bool reloaded = false;
        bool signal() const;
        void increment();
    public:
        uint8_t read(uint16_t address) const;
        void afterBoot() { divider = 0xABC8; }
        bool audioBit() const { return (divider & 0x1000) != 0; }
        void write(uint16_t address, uint8_t value);
        void tick(int cycles, Interrupts& interrupts);
};

#endif
