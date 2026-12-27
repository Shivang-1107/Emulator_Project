#ifndef SERIAL_H
#define SERIAL_H
#include <cstdint>
#include "../interrupts/interrupts.h"
class Printer;
class Serial {
    friend class StateCodec;
    uint8_t data = 0;
    uint8_t control = 0;
    int cycles = 0;
    int phase = 0;
    int bits = 0;
    unsigned int completed = 0;
    bool shift(bool incoming, Interrupts& interrupts);
public:
    uint8_t read(uint16_t address) const;
    void write(uint16_t address, uint8_t value);
    void advance(int elapsed) { phase = (phase + elapsed) & 511; }
    void align(int value) { phase = value; }
    void tick(int elapsed, Interrupts& interrupts, Printer* printer = nullptr);
    void tickLinked(int elapsed, Interrupts& interrupts, Serial& peer, Interrupts& peerInterrupts);
    bool internal() const { return (control & 0x81) == 0x81; }
    bool externalClock(bool incoming, Interrupts& interrupts);
    unsigned int transferCount() const;
};
#endif
