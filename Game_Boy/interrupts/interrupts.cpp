#include "interrupts.h"

uint8_t Interrupts::readEnable() const { return enable; }
void Interrupts::writeEnable(uint8_t value) { enable = value; }
uint8_t Interrupts::readFlags() const { return flags | 0xE0; }
void Interrupts::writeFlags(uint8_t value) { flags = value & 0x1F; }
void Interrupts::request(Interrupt interrupt) {
    flags |= 1 << static_cast<uint8_t>(interrupt);
}
void Interrupts::acknowledge(Interrupt interrupt) {
    flags &= ~(1 << static_cast<uint8_t>(interrupt));
}
uint8_t Interrupts::pending() const { return enable & flags & 0x1F; }
