#include "files.h"
#include "savestate.h"
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static uint32_t checksum(const Bytes& bytes) {
    uint32_t value = 2166136261u;
    for (auto byte : bytes) value = (value ^ byte) * 16777619u;
    return value;
}

class StateCodec {
    Bytes& bytes;
    bool reading;
    size_t pos = 0;
    bool valid = true;

    void field(uint8_t& value) {
        if (!reading) bytes.push_back(value);
        else if (pos < bytes.size()) value = bytes[pos++];
        else valid = false;
    }
    void field(bool& value) {
        uint8_t bit = value;
        field(bit);
        if (bit > 1) valid = false;
        value = bit != 0;
    }
    template<class T> void field(T& value) {
        unsigned result = 0;
        for (unsigned shift = 0; shift < sizeof(T) * 8; shift += 8) {
            uint8_t byte = static_cast<unsigned>(value) >> shift;
            field(byte);
            result |= unsigned(byte) << shift;
        }
        if (reading) value = static_cast<T>(result);
    }
    template<class... T> void fields(T&... values) { (field(values), ...); }
    template<class T> void array(T& values) {
        for (auto& value : values) field(value);
    }
public:
    StateCodec(Bytes& data, bool load) : bytes(data), reading(load) {}

    static SaveSlots slots(const CPU& cpu, const fs::path& root) {
        const auto& rom = cpu.memory.cartridge.rom;
        bool demo = rom.size() == 0x8000;
        uint64_t id = 14695981039346656037ull;
        for (auto byte : rom) {
            if (byte) demo = false;
            id = (id ^ byte) * 1099511628211ull;
        }
        auto folder = root / "states" / (demo ? "demo" : std::to_string(id));
        SaveSlots paths;
        for (size_t i = 0; i < paths.size(); i++)
            paths[i] = folder / ("slot" + std::to_string(i + 1) + ".gbstate");
        if (demo) paths[0] = root / "demo.gbstate";
        return paths;
    }

    bool transfer(CPU& cpu, DemoState& demo) {
        auto& m = cpu.memory;
        if (!reading && m.bootMapped) return false;
        if (reading) m.bootMapped = false;
        auto& cart = m.cartridge;
        unsigned magic = 0x54534247, version = 5, romId = checksum(cart.rom);
        fields(magic, version, romId);
        if (magic != 0x54534247 || (version < 1 || version > 5) || romId != checksum(cart.rom)) return false;
        auto& r = cpu.reg;
        fields(r.a, r.f, r.b, r.c, r.d, r.e, r.h, r.l, r.sp, r.pc);
        fields(cpu.ime, cpu.imeDelay, cpu.halted, cpu.stopped, cpu.haltBug, cpu.locked);
        fields(cart.bank, cart.upper, cart.mode, cart.enabled);
        array(cart.ram);
        array(m.vram);
        array(m.wram);
        array(m.oam);
        array(m.io);
        array(m.hram);
        fields(m.interruptController.enable, m.interruptController.flags);
        auto& t = m.timer;
        fields(t.divider, t.tima, t.tma, t.tac, t.reloadDelay);
        auto& p = m.ppu;
        array(p.registers);
        array(p.pixels);
        fields(p.dot, p.line, p.windowLine, p.statSignal, p.frames);
        auto& j = m.joypad;
        fields(j.selection, j.pressed, j.wake);
        auto& s = m.serial;
        fields(s.data, s.control, s.cycles, s.bits, s.completed);
        auto& d = m.dma;
        fields(d.page, d.index, d.countdown, d.startup, d.completed);
        auto& a = m.apu;
        array(a.r);
        for (auto& c : a.ch) {
            fields(c.on, c.timer, c.phase, c.length, c.volume, c.envelope);
            if ((c.on && !c.timer) || unsigned(c.phase) >= 32 || unsigned(c.timer) > 4000000 ||
                unsigned(c.length) > 256 || unsigned(c.volume) > 15 || unsigned(c.envelope) > 8) return false;
        }
        fields(a.power, a.sequencer, a.frame, a.sampleClock, a.lfsr, a.sweepClock, a.shadow);
        fields(demo.frame, demo.spriteX, demo.spriteY, demo.demoBank, demo.sound, demo.paused, demo.dmaUpdates);
        if (version >= 2) {
            if (!reading && cart.clockPresent) cart.updateClock(Banking::now());
            array(cart.clock);
            array(cart.latched);
            fields(p.firstLine, p.comparison, d.blocked, s.phase, a.waveAccess, a.waveBuffer);
            fields(cart.latch, cart.hasLatch, cart.motor, t.reloaded, p.transferEnd, p.windowTriggered);
            fields(a.leftSum, a.rightSum, a.ticks, a.leftDC, a.rightDC, a.sweepEnabled, a.subtracted);
        } else {
            p.firstLine = false;
            p.comparison = p.ly() == p.registers[5];
            d.blocked = d.active();
            s.phase = s.cycles;
            a.waveAccess = a.waveBuffer = 0;
            cart.hasLatch = cart.motor = t.reloaded = false;
            p.transferEnd = 252;
            p.windowTriggered = p.line >= p.registers[10];
            a.leftSum = a.rightSum = a.ticks = a.leftDC = a.rightDC = 0;
            a.sweepEnabled = (a.r[0] & 0x77) != 0;
            a.subtracted = false;
        }
        auto& q = p.pipe;
        if (reading) q = {};
        if (version >= 3) {
            array(q.bg); array(q.obj); array(q.flags); array(q.sprites);
            fields(q.x, q.remaining, q.delay, q.count, q.next, q.window);
            if (q.x < -15 || q.x > 160 || unsigned(q.remaining) > 8 || unsigned(q.delay) > 128 ||
                unsigned(q.count) > 10 || unsigned(q.next) > unsigned(q.count)) return false;
            for (auto index : q.sprites) if (index >= 40) return false;
            for (auto color : q.bg) if (color > 3) return false;
            for (auto color : q.obj) if (color > 3) return false;
        }
        if (version >= 4) {
            fields(q.phase, q.spritePhase, q.tile, q.low, q.high, q.spriteLow,
                   q.control, q.wx, q.pendingWX, q.column, q.fine, q.insert, q.lateWindow, q.windowArmed);
            array(q.palettes);
            if (unsigned(q.phase) > 7 || unsigned(q.spritePhase) > 5 || q.fine > 7 || q.delay > 7) return false;
        } else {
            if (p.line < 144 && p.dot >= 80 && p.dot < p.transferEnd) {
                q = {};
                q.delay = 7;
                q.remaining = 8;
            } else if (p.dot >= 80) q.x = 160;
        }
        if (version >= 5) {
            array(q.spriteX);
            array(q.spriteY);
            bool connected = m.printer.has_value();
            field(connected);
            if (reading) m.printer.reset();
            if (connected) {
                if (reading) m.printer.emplace();
                auto& printer = *m.printer;
                fields(printer.input, printer.response, printer.bit, printer.idle,
                       printer.busy, printer.status, printer.ready);
                unsigned length = static_cast<unsigned>(printer.packet.size());
                unsigned data = static_cast<unsigned>(printer.tiles.size());
                fields(length, data);
                if (length > 649 || data > 8192 || unsigned(printer.bit) > 7 ||
                    unsigned(printer.idle) > 419431 || unsigned(printer.busy) > 419430 ||
                    (printer.ready && (!data || data % 320))) return false;
                printer.packet.resize(length);
                printer.tiles.resize(data);
                array(printer.packet);
                array(printer.tiles);
                if (length >= 6 && length > 9u + printer.packet[4] + 256u * printer.packet[5]) return false;
            }
        } else if (p.dot < 80) {
            q = {};
            if (p.enabled() && p.line < 144 && !d.active())
                for (int i = 0; i < p.dot / 2; ++i) p.scanObject(i, m.oam);
        } else {
            for (int i = 0; i < q.count; ++i) {
                q.spriteX[i] = m.oam[q.sprites[i]*4+1];
                q.spriteY[i] = m.oam[q.sprites[i]*4];
            }
        }
        if (reading) {
            if (version < 5) m.printer.reset();
            cart.lastUpdate = Banking::now();
            cart.dirty = false;
            cart.writeOrder = 0;
        }
        return valid && unsigned(s.phase) < 512 && unsigned(a.waveAccess) <= 2 && p.transferEnd >= 252 && p.transferEnd <= 375 &&
            unsigned(a.ticks) < 88 && a.leftSum >= -42240 && a.leftSum <= 42240 &&
            a.rightSum >= -42240 && a.rightSum <= 42240 &&
            a.leftDC >= -3932160 && a.leftDC <= 3932160 &&
            a.rightDC >= -3932160 && a.rightDC <= 3932160 && (!reading || pos == bytes.size()) &&
            unsigned(cpu.imeDelay) <= 2 && unsigned(cart.bank) <= 511 &&
            unsigned(cart.upper) <= 255 && unsigned(cart.mode) <= 1 &&
            unsigned(t.reloadDelay) <= 4 && unsigned(p.dot) < 456 && unsigned(p.line) < 154 &&
            unsigned(p.windowLine) <= 255 && unsigned(s.cycles) < 512 && unsigned(s.bits) <= 8 &&
            unsigned(d.index) <= 160 && unsigned(d.countdown) <= 4 && unsigned(d.startup) <= 4 &&
            unsigned(a.sequencer) < 8192 && unsigned(a.frame) < 8 && unsigned(a.sampleClock) < 4194304 &&
            unsigned(a.lfsr) <= 32767 && unsigned(a.sweepClock) <= 8 && unsigned(a.shadow) <= 2047 &&
            unsigned(demo.spriteX) <= 152 && unsigned(demo.spriteY) <= 136 &&
            demo.demoBank >= 1 && demo.demoBank <= 3 && unsigned(demo.sound) <= 4;
    }

    static bool restore(Bytes& bytes, CPU& cpu, DemoState& demo, bool multiplayer) {
        auto memory = std::make_unique<Memory>(cpu.memory);
        CPU candidate(*memory);
        DemoState next;
        if (!StateCodec(bytes, true).transfer(candidate, next) || (memory->printer && multiplayer)) return false;
        memory->audio().takeSamples();
        cpu.memory = std::move(*memory);
        cpu.reg = candidate.reg;
        cpu.ime = candidate.ime;
        cpu.imeDelay = candidate.imeDelay;
        cpu.halted = candidate.halted;
        cpu.stopped = candidate.stopped;
        cpu.haltBug = candidate.haltBug;
        cpu.locked = candidate.locked;
        demo = next;
        return true;
    }
};

SaveSlots stateSlots(const CPU& cpu) {
    auto root = dataDirectory();
    return root.empty() ? SaveSlots{} : StateCodec::slots(cpu, root);
}

bool saveState(const fs::path& path, CPU& cpu, DemoState& demo) {
    if (path.empty()) return false;
    std::error_code error;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), error);
    if (error) return false;
    Bytes bytes;
    bytes.reserve(256 * 1024);
    if (!StateCodec(bytes, false).transfer(cpu, demo)) return false;
    auto sum = checksum(bytes);
    for (int i = 0; i < 4; i++) bytes.push_back(sum >> (8 * i));
    return writeAtomic(path, bytes);
}

bool loadState(const fs::path& path, CPU& cpu, DemoState& demo, bool multiplayer) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (size < 16 || size > 512 * 1024) return false;
    Bytes bytes(static_cast<size_t>(size) - 4);
    uint32_t sum = 0;
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    for (int i = 0; i < 4; i++) sum |= uint32_t(file.get()) << (8 * i);
    return file && sum == checksum(bytes) && StateCodec::restore(bytes, cpu, demo, multiplayer);
}
