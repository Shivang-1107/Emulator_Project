#ifndef JOYPAD_H
#define JOYPAD_H
#include <cstdint>
#include "../interrupts/interrupts.h"
enum class Button { Right, Left, Up, Down, A, B, Select, Start };
class Joypad {
    friend class StateCodec;
    uint8_t selection = 0x30;
    uint8_t pressed = 0;
    bool wake = false;
    void detect(uint8_t before, Interrupts& interrupts);
public:
    uint8_t read() const;
    void write(uint8_t value, Interrupts& interrupts);
    void set(Button button, bool down, Interrupts& interrupts);
    bool held(Button button) const;
    bool consumeWake();
};
#endif
