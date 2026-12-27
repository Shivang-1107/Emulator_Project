#include "boot.h"
#include <fstream>
#include <stdexcept>
#include <algorithm>

BootImage readBoot(const std::filesystem::path& path) {
    BootImage image{};
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != 256)
        throw std::runtime_error("Choose a 256-byte DMG boot ROM.");
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(image.data()), image.size()))
        throw std::runtime_error("Could not read the boot ROM.");
    return image;
}

BootImage builtInBoot() {
    BootImage image{};
    const uint8_t initializeHardware[] = {
        0x31, 0xFE, 0xFF,
        0x3E, 0xFC, 0xE0, 0x47,
        0x3E, 0x80, 0xE0, 0x26,
        0x3E, 0x77, 0xE0, 0x24,
        0x3E, 0xF3, 0xE0, 0x25,
        0x3E, 0xFF, 0xE0, 0x48, 0xE0, 0x49,
        0x3E, 0x91, 0xE0, 0x40,
        0x01, 0xB0, 0x01, 0xC5, 0xF1,
        0x01, 0x13, 0x00, 0x11, 0xD8, 0x00, 0x21, 0x4D, 0x01,
        0xE0, 0x0F, 0xC3, 0xFE, 0x00
    };
    static_assert(sizeof(initializeHardware) <= 0xFE);
    std::copy(std::begin(initializeHardware), std::end(initializeHardware), image.begin());
    image[0xFE] = 0xE0;
    image[0xFF] = 0x50;
    return image;
}
