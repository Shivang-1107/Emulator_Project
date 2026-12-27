#include "joypad.h"
uint8_t Joypad::read() const {
    uint8_t low = 15;
    if (!(selection & 0x10)) low &= ~(pressed & 15);
    if (!(selection & 0x20)) low &= ~(pressed >> 4);
    return 0xC0 | selection | low;
}
void Joypad::detect(uint8_t before, Interrupts& interrupts) {
    if (before & ~read() & 15) {
        interrupts.request(Interrupt::Joypad);
        wake = true;
    }
}
void Joypad::write(uint8_t value, Interrupts& interrupts) {
    uint8_t before = read();
    selection = value & 0x30;
    detect(before, interrupts);
}
void Joypad::set(Button button, bool down, Interrupts& interrupts) {
    uint8_t before = read();
    uint8_t mask = 1 << static_cast<int>(button);
    if (down) pressed |= mask;
    else pressed &= ~mask;
    detect(before, interrupts);
}
bool Joypad::held(Button button) const { return pressed & (1 << static_cast<int>(button)); }
bool Joypad::consumeWake() { bool result = wake; wake = false; return result; }
