#include "printer.h"
#include <algorithm>

bool Printer::clock(bool outgoing) {
    const bool incoming = response & (0x80 >> bit);
    input = static_cast<uint8_t>((input << 1) | (outgoing ? 1 : 0));
    idle = 0;
    if (++bit == 8) {
        bit = 0;
        receive(input);
        input = 0;
    }
    return incoming;
}

void Printer::tick(int cycles) {
    if (busy && cycles >= busy) {
        busy = 0;
        status = 4;
    } else if (busy) busy -= cycles;
    if (idle >= 419431) return;
    idle += std::min(cycles, 419431 - idle);
    if (idle >= 419431) {
        packet.clear();
        input = response = bit = 0;
        if (!busy) {
            ready = false;
            tiles.clear();
            status = 0;
        }
    }
}

void Printer::receive(uint8_t value) {
    response = 0;
    if (packet.empty() && value != 0x88) return;
    if (packet.size() == 1 && value != 0x33) {
        if (value != 0x88) packet.clear();
        return;
    }
    packet.push_back(value);
    if (packet.size() < 6) return;
    const int size = packet[4] + 256 * packet[5];
    if (size > 640) {
        status |= 16;
        packet.clear();
        return;
    }
    const int offset = static_cast<int>(packet.size()) - size;
    if (offset == 8) response = 0x81;
    if (offset == 9) {
        uint16_t sum = 0;
        for (int i = 2; i < size + 6; ++i) sum += packet[i];
        if (sum != packet[size+6] + 256 * packet[size+7]) {
            status |= 1;
            response = status;
        } else {
            response = status;
            execute(size);
            if (status & 0x11 || packet[2] == 1) response = status;
        }
    }
    if (offset == 10) packet.clear();
}

bool Printer::appendData(int size) {
    Bytes decoded;
    if (!packet[3]) decoded.assign(packet.begin()+6, packet.begin()+6+size);
    else {
        int end = size + 6;
        for (int pos = 6; pos < end;) {
            int token = packet[pos++];
            bool repeat = token & 128;
            int length = (token & 127) + (repeat ? 2 : 1);
            if (decoded.size() + length > 640 || pos + (repeat ? 1 : length) > end) return false;
            if (repeat) decoded.insert(decoded.end(), length, packet[pos++]);
            else {
                decoded.insert(decoded.end(), packet.begin()+pos, packet.begin()+pos+length);
                pos += length;
            }
        }
    }
    if (tiles.size() + decoded.size() > 8192) return false;
    tiles.insert(tiles.end(), decoded.begin(), decoded.end());
    return true;
}

void Printer::execute(int size) {
    const auto command = packet[2];
    if (packet[3] > 1 || (packet[3] && command != 4)) {
        status |= 16;
        return;
    }
    if (command == 1 && !size) {
        tiles.clear();
        ready = false;
        busy = status = 0;
    } else if (command == 15 && !size) {
        return;
    } else if (busy) {
        return;
    } else if (command == 4) {
        if (size && !appendData(size)) {
            status |= 16;
            return;
        }
        ready = !size && !tiles.empty() && tiles.size() % 320 == 0;
        status = tiles.empty() ? 0 : 8;
    } else if (command == 2 && size == 4) {
        if (!ready) return;
        if (packet[6]) render(packet[7], packet[8], packet[9] & 127);
        tiles.clear();
        ready = false;
        busy = 419430;
        status = 6;
    } else status |= 16;
}

void Printer::render(uint8_t margins, uint8_t palette, uint8_t exposure) {
    const int top = (margins >> 4) * 8;
    const int height = static_cast<int>(tiles.size() / 40);
    page.assign((top + height + (margins & 15)*8) * 160, 0xFFFFFF);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < 160; ++x) {
            int addr = ((y / 8) * 20 + x / 8) * 16 + (y & 7) * 2;
            int shift = 7 - (x & 7);
            int color = ((tiles[addr] >> shift) & 1) | (((tiles[addr+1] >> shift) & 1) << 1);
            int shade = (palette >> (2*color)) & 3;
            int ink = std::min(255, (shade * 85 * (192 + exposure) + 128) / 256);
            page[(top+y)*160+x] = (255 - ink) * 0x010101;
        }
    }
    ++prints;
}

Printer Printer::selfTest() {
    Printer device;
    auto send = [&](uint8_t command, const Bytes& data) {
        Bytes bytes{0x88,0x33,command,0,static_cast<uint8_t>(data.size()),static_cast<uint8_t>(data.size() >> 8)};
        bytes.insert(bytes.end(),data.begin(),data.end());
        uint16_t sum = 0;
        for (size_t i = 2; i < bytes.size(); ++i) sum += bytes[i];
        bytes.insert(bytes.end(),{static_cast<uint8_t>(sum),static_cast<uint8_t>(sum >> 8),0,0});
        for (auto byte : bytes)
            for (int bit = 7; bit >= 0; --bit) device.clock((byte >> bit) & 1);
    };
    send(1,{});
    Bytes strip(640);
    for (int t = 0; t < 40; ++t) {
        int shade = (t % 20) / 5;
        for (int row = 0; row < 8; ++row) {
            strip[t*16+row*2] = shade & 1 ? 255 : 0;
            strip[t*16+row*2+1] = shade & 2 ? 255 : 0;
        }
    }
    send(4,strip);
    for (int i = 0; i < 640; ++i) strip[i] = i & 2 ? 0xAA : 0x55;
    send(4,strip);
    send(4,{});
    send(2,{1,0x11,0xE4,0x40});
    return device;
}
