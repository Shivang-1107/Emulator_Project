#include "timer.h"

bool Timer::signal() const {
    int bits[] = {9, 3, 5, 7};
    return (tac & 4) && (divider & (1 << bits[tac & 3]));
}

void Timer::increment() {
    if (reloadDelay != 0) return;
    if (tima == 0xFF) {
        tima = 0;
        reloadDelay = 4;
    } else {
        tima++;
    }
}

uint8_t Timer::read(uint16_t address) const {
    switch (address) {
        case 0xFF04: return divider >> 8;
        case 0xFF05: return tima;
        case 0xFF06: return tma;
        case 0xFF07: return tac | 0xF8;
        default: return 0xFF;
    }
}

void Timer::write(uint16_t address, uint8_t value) {
    bool oldSignal = signal();
    switch (address) {
        case 0xFF04:
            divider = 0;
            if (oldSignal && !signal()) increment();
            break;
        case 0xFF05:
            if (reloaded) return;
            tima = value;
            reloadDelay = 0;
            break;
        case 0xFF06:
            tma = value;
            if (reloaded) tima = value;
            break;
        case 0xFF07:
            tac = value & 7;
            if (oldSignal && !signal()) increment();
            break;
    }
}

void Timer::tick(int cycles, Interrupts& interrupts) {
    for (int i = 0; i < cycles; i++) {
        reloaded = false;
        if (reloadDelay > 0 && --reloadDelay == 0) {
            tima = tma;
            reloaded = true;
            interrupts.request(Interrupt::Timer);
        }
        bool oldSignal = signal();
        divider++;
        if (oldSignal && !signal()) increment();
    }
}
