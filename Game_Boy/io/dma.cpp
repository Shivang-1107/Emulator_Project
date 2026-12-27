#include "dma.h"
void DMA::start(uint8_t value) {
    blocked = active() || blocked;
    page = value;
    index = 0;
    startup = 4;
    countdown = 4;
}
int DMA::tick() {
    if (!active()) { blocked = false; return -1; }
    if (startup > 0) { startup--; return -1; }
    blocked = true;
    if (--countdown != 0) return -1;
    countdown = 4;
    int destination = index++;
    if (index == 160) completed++;
    return destination;
}
bool DMA::conflicts(uint16_t address) const {
    if (!blocked || address >= 0xFF00) return false;
    if (address >= 0xFE00) return true;
    bool vram = address >= 0x8000 && address < 0xA000;
    return vram == (page >= 0x80 && page < 0xA0);
}
bool DMA::active() const { return index < 160; }
uint16_t DMA::source() const { return static_cast<uint16_t>(page) << 8; }
uint8_t DMA::read() const { return page; }
int DMA::bytesCopied() const { return index; }
unsigned int DMA::transferCount() const { return completed; }
