#include "serial.h"
#include "printer.h"
uint8_t Serial::read(uint16_t address) const { return address == 0xFF01 ? data : control | 0x7E; }
void Serial::write(uint16_t address, uint8_t value) {
    if (address == 0xFF01) data = value;
    else { control = value & 0x81; cycles = phase; bits = 0; }
}
bool Serial::shift(bool incoming, Interrupts& interrupts) {
    bool outgoing = data & 0x80;
    data = static_cast<uint8_t>((data << 1) | (incoming ? 1 : 0));
    if (++bits == 8) {
        control &= ~0x80;
        completed++;
        interrupts.request(Interrupt::Serial);
    }
    return outgoing;
}
void Serial::tick(int elapsed, Interrupts& interrupts, Printer* printer) {
    if ((control & 0x81) != 0x81) return;
    cycles += elapsed;
    while (cycles >= 512 && (control & 0x80)) {
        cycles -= 512;
        shift(!printer || printer->clock(data & 0x80), interrupts);
        if (!internal()) cycles = 0;
    }
}
bool Serial::externalClock(bool incoming, Interrupts& interrupts) {
    if ((control & 0x81) != 0x80) return true;
    return shift(incoming, interrupts);
}
unsigned int Serial::transferCount() const { return completed; }

void Serial::tickLinked(int elapsed, Interrupts& interrupts, Serial& peer, Interrupts& peerInterrupts) {
    if (!internal()) return;
    cycles += elapsed;
    while (cycles >= 512 && internal()) {
        cycles -= 512;
        bool incoming = peer.externalClock((data & 0x80) != 0, peerInterrupts);
        shift(incoming, interrupts);
        if (!internal()) cycles = 0;
    }
}
