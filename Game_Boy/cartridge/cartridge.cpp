#include "cartridge.h"
#include <stdexcept>
#include <fstream>

std::vector<uint8_t> loadROM(const std::filesystem::path& filepath) {
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Could not open this ROM.");
    const std::streamoff length = file.tellg();
    const int prefix = length % 16384 == 512 ? 512 : 0;
    const auto size = length - prefix;
    if (size < 32768 || size > 8388608)
        throw std::runtime_error("Expected a Game Boy ROM between 32 KB and 8 MB.");
    std::vector<uint8_t> buffer(static_cast<size_t>(size));
    file.seekg(prefix);
    if (!file.read(reinterpret_cast<char*>(buffer.data()), size))
        throw std::runtime_error("Could not read the entire ROM.");
    if (buffer[0x148] > 8 || size != getROMSizeKB(buffer[0x148]) * 1024)
        throw std::runtime_error("ROM size does not match the cartridge header.");
    if (calculateChecksum(buffer) != buffer[0x14D])
        throw std::runtime_error("Invalid cartridge header checksum.");
    if (buffer[0x143] == 0xC0)
        throw std::runtime_error("This game requires Game Boy Color hardware.");
    return buffer;
}

CartridgeHeader parseHeader(const std::vector<uint8_t>& romData) {
    CartridgeHeader header;

    header.title = "";
    for (int i = 0x0134; i < (romData[0x143] & 0x80 ? 0x143 : 0x144); i++) {
        char c = static_cast<char>(romData[i]);
        if (c == '\0') break;
        header.title += c;
    }

    header.cartridgeType = romData[0x0147];
    header.romSizeCode   = romData[0x0148];
    header.ramSizeCode   = romData[0x0149];
    header.headerChecksum = romData[0x014D];

    return header;
}

uint8_t calculateChecksum(const std::vector<uint8_t>& romData) {
    int x = 0;
    for (int i = 0x0134; i <= 0x014C; i++) {
        x = x - romData[i] - 1;
    }
    return static_cast<uint8_t>(x & 0xFF);
}

int getROMSizeKB(uint8_t romSizeCode) {
    return 32 * (1 << romSizeCode);
}

int getRAMSizeKB(uint8_t ramSizeCode) {
    switch (ramSizeCode) {
        case 0: return 0;
        case 1: return 2;
        case 2: return 8;
        case 3: return 32;
        case 4: return 128;
        case 5: return 64;
        default: return -1;
    }
}
