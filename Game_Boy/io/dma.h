#ifndef DMA_H
#define DMA_H
#include <cstdint>
class DMA {
    friend class StateCodec;
    uint8_t page = 0xFF;
    bool blocked = false;
    int index = 160;
    int countdown = 0;
    int startup = 0;
    unsigned int completed = 0;
public:
    void start(uint8_t value);
    int tick();
    bool active() const;
    int busWord() const { return active() && !startup ? index & ~1 : -1; }
    bool conflicts(uint16_t address) const;
    uint16_t source() const;
    uint8_t read() const;
    int bytesCopied() const;
    unsigned int transferCount() const;
};
#endif
