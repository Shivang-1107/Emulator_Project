#include "checks.h"
#include "frontend/speed.h"
#include <cmath>
#include <iostream>
#include "cartridge/cartridge.h"
#include <stdexcept>
#include "emulator/emulator.h"
#include "savestate/files.h"
#include <algorithm>

using Bytes = std::vector<uint8_t>;

bool migrationChecks() {
    namespace fs = std::filesystem;
    auto dir=testDirectory();
    if (dir.empty()) return false;
    auto debug=dir/"Debug", release=dir/"Release", shared=dir/"shared";
    auto game=fs::path("states")/"12345";
    auto slot=game/"slot10.gbstate";
    auto battery=game/"battery.sav";
    bool ok=writeAtomic(debug/slot,{1}) && writeAtomic(release/slot,{2,2}) &&
        writeAtomic(debug/battery,{3}) && writeAtomic(debug/"settings.cfg",{4}) &&
        writeAtomic(debug/game/"other.gb",{5}) && writeAtomic(shared/battery,{6,6});
    if (ok) {
        fs::last_write_time(debug/slot,fs::last_write_time(release/slot)-std::chrono::hours(1));
        ok=importLegacy({debug,release},shared) && fs::file_size(shared/slot)==2 &&
           fs::file_size(shared/battery)==2 && fs::exists(shared/"settings.cfg") &&
           !fs::exists(shared/game/"other.gb") && fs::exists(debug/battery) &&
           writeAtomic(debug/slot,{7,7,7}) && importLegacy({debug,release},shared) &&
           fs::file_size(shared/slot)==2;
    }
    fs::remove_all(dir);
    return ok;
}

bool tempoChecks() {
    SpeedControl control;
    control.key(true);
    if (control.speed()!=2) return false;
    control.key(false);
    if (control.speed()!=1) return false;
    control.toggle=true;
    control.key(true);
    control.key(false);
    if (control.speed()!=2) return false;
    control.key(true);
    if (control.speed()!=1) return false;
    PlaybackRate rate;
    auto now = std::chrono::steady_clock::now();
    for (int i=0;i<100;i++) {
        rate.measure(4,now);
        now += std::chrono::microseconds(8371);
    }
    if (std::abs(rate.measure(4,now)-2)>0.01) return false;
    Tempo tempo;
    for (int speed : {1,2,3,4}) {
        tempo.reset();
        int frames=0, crossings=0, last=0;
        for (int block=0;block<60*speed;block++) {
            std::vector<int16_t> input;
            for (int i=0;i<800;i++) {
                auto sample=static_cast<int16_t>(16000*std::sin((block*800+i)*440*6.283185307179586/48000));
                input.push_back(sample);
                input.push_back(-sample);
            }
            const auto& data=tempo.process(input,speed);
            if ((speed==1 && data!=input) || data.size()>4096 || data.size()%2) return false;
            for (size_t i=0;i<data.size();i+=2) {
                if (data[i]!=-data[i+1] || std::abs(data[i]-last)>1800) return false;
                if (last<=0 && data[i]>0) ++crossings;
                last=data[i];
                frames++;
            }
        }
        if (std::abs(frames-48000)>960) return false;
        double hz=crossings*48000.0/frames;
        std::cout << speed << "x: " << frames << " stereo frames, " << hz << " Hz\n";
        if (std::abs(hz-440)>3) return false;
    }
    tempo.reset();
    std::vector<int16_t> silence(1600);
    if (tempo.process(silence,1)!=silence) return false;
    std::vector<int16_t> loud(1600,16000);
    if (!tempo.process(loud,4).empty()) return false;
    auto& fast=tempo.process(loud,4);
    if (fast.empty() || fast.front()!=0 || fast.back()!=16000) return false;
    auto& normal=tempo.process(silence,1);
    return normal.front()==16000 && normal.back()==0 && tempo.process(silence,1)==silence;
}

static bool sharedChecks(const std::filesystem::path& dir) {
    Bytes rom(32768);
    std::fill(rom.begin()+0x134,rom.begin()+0x143,'A');
    rom[0x143]=0x80;
    rom[0x147]=9;
    rom[0x149]=2;
    rom[0x14D]=calculateChecksum(rom);
    Bytes wrapped(512,0x55);
    wrapped.insert(wrapped.end(),rom.begin(),rom.end());
    auto path=dir/"test.gbc";
    if (!writeAtomic(path,wrapped) || loadROM(path)!=rom || parseHeader(rom).title.size()!=15) return false;
    Memory a(rom), b(loadROM(path));
    CPU first(a), second(b);
    DemoState state;
    auto paths=stateSlots(first);
    if (paths.size()!=10 || paths!=stateSlots(second) || paths.back().filename()!="slot10.gbstate") return false;
    auto slot=dir/paths.back().filename();
    auto& x=a.cart();
    auto& y=b.cart();
    auto saved=[&](int value) {
        Banking check(rom);
        return x.saveSharedBattery(dir,y) && check.loadBattery(dir) && check.read(0xA000)==value;
    };
    x.write(0xA000,1);
    if (!saveState(slot,first,state)) return false;
    y.write(0xA000,2);
    if (!saved(2) || !saved(2) || x.read(0xA000)!=1) return false;
    y.write(0xA000,3);
    x.write(0xA000,4);
    if (!saved(4) || !loadState(slot,second,state,true) || y.read(0xA000)!=1 ||
        x.read(0xA000)!=4 || !saved(4)) return false;
    y.write(0xA000,5);
    if (!saved(5)) return false;
    a.printer.emplace();
    if (!saveState(slot,first,state) || loadState(slot,second,state,true) || b.printer) return false;
    rom[0x143]=0xC0;
    rom[0x14D]=calculateChecksum(rom);
    if (!writeAtomic(path,rom)) return false;
    try { loadROM(path); return false; } catch (const std::runtime_error&) {}
    return true;
}

bool advancedChecks() {
    auto dir=testDirectory();
    if (dir.empty()) return false;
    bool ok=sharedChecks(dir);
    for (auto file : {"test.gbc","slot10.gbstate","battery.sav"}) std::filesystem::remove(dir/file);
    std::filesystem::remove(dir);
    Bytes rom(4194304);
    rom[0x147]=0x13;
    rom[0x149]=5;
    rom[0x4000*129]=77;
    Banking cart(rom);
    cart.write(0x2000,129);
    cart.write(0,10);
    cart.write(0x4000,7);
    cart.write(0xA000,99);
    cart.write(0x4000,3);
    if (cart.read(0xA000)!=0) return false;
    cart.write(0x4000,7);
    return ok && cart.read(0x4000)==77 && cart.read(0xA000)==99;
}

static uint8_t transfer(Memory& memory, uint8_t byte) {
    memory.write(0xFF01,byte);
    memory.write(0xFF02,0x81);
    memory.tick(4096);
    return memory.read(0xFF01);
}

static int packet(Memory& memory, uint8_t command, Bytes data = {}, bool compressed = false, int error = 0) {
    Bytes buffer{0x88,0x33,command,static_cast<uint8_t>(compressed),
                 static_cast<uint8_t>(data.size()),static_cast<uint8_t>(data.size() >> 8)};
    buffer.insert(buffer.end(),data.begin(),data.end());
    unsigned sum = error;
    for (size_t i = 0; i < buffer.size(); ++i) {
        if (i >= 2) sum += buffer[i];
        if (transfer(memory,buffer[i])) return -1;
    }
    if (transfer(memory,static_cast<uint8_t>(sum)) ||
        transfer(memory,static_cast<uint8_t>(sum >> 8)) || transfer(memory,0) != 0x81) return -1;
    return transfer(memory,0);
}

static bool restoreTransfer(Memory& m, const std::filesystem::path& path) {
    CPU cpu(m);
    DemoState state;
    if (packet(m,1) || packet(m,4,Bytes(320,0xFF)) || packet(m,4)!=8) return false;
    transfer(m,0x88);
    m.write(0xFF01,0x33);
    m.write(0xFF02,0x81);
    m.tick(1536);
    if (!saveState(path,cpu,state)) return false;
    m.printer.reset();
    m.tick(8192);
    if (!loadState(path,cpu,state) || !m.printer) return false;
    m.tick(2560);
    for (auto byte : {2,0,4,0,1,0,0xE4,64,0x2B,1}) if (transfer(m,byte)) return false;
    if (transfer(m,0)!=0x81 || transfer(m,0)!=8 || m.printer->count()!=1) return false;
    const auto& page = m.printer->pixels();
    return page.size()==1280 && std::all_of(page.begin(),page.end(),[](auto c){return c==0;});
}

static bool printerProgram() {
    Bytes rom(32768);
    Bytes code{0x21,0,2,0x06,10,0x2A,0xE0,1,0x3E,0x81,0xE0,2,
               0xF0,2,0xCB,0x7F,0x20,0xFA,0xF0,1,0x4F,0x05,0x20,0xED,0x76};
    Bytes probe{0x88,0x33,15,0,0,0,15,0,0,0};
    std::copy(code.begin(),code.end(),rom.begin()+0x100);
    std::copy(probe.begin(),probe.end(),rom.begin()+0x200);
    Memory memory(rom,builtInBoot());
    CPU cpu(memory);
    memory.printer.emplace();
    bool acknowledged = false;
    for (int i = 0; i < 10000 && !cpu.isHalted(); ++i) {
        if (cpu.step() <= 0) return false;
        if (cpu.reg.pc == 0x115 && cpu.reg.b == 2 && cpu.reg.c == 0x81) acknowledged = true;
    }
    return acknowledged && cpu.isHalted() && !cpu.reg.c && memory.serialPort().transferCount()==10 &&
           (memory.read(0xFF0F) & 8);
}

bool printerChecks() {
    if (!printerProgram()) return false;
    Memory m(Bytes(32768));
    if (transfer(m,0x88)!=255) return false;
    m.printer.emplace();
    if (packet(m,15)!=0 || packet(m,1)!=0 || packet(m,4,{1},false,1)!=1) return false;
    if (packet(m,1) || packet(m,4,{0x80},true)!=16 || packet(m,1)) return false;
    if (packet(m,4,{1,0x55,0x33,0xFF,0,0xFF,0,0xBA,0},true) || packet(m,15)!=8) return false;
    if (packet(m,2,{1,0,0xE4,64})!=8 || m.printer->count()) return false;
    if (packet(m,4)!=8 || packet(m,2,{1,0x11,0xE4,64})!=8 || packet(m,15)!=6) return false;
    const auto& pixels = m.printer->pixels();
    if (pixels.size()!=160*24 || pixels[0]!=0xFFFFFF || pixels[1280]!=0xFFFFFF ||
        pixels[1281]!=0xAAAAAA || pixels[1282]!=0x555555 || pixels[1283]!=0) return false;
    m.tick(380000);
    if (packet(m,15)!=4) return false;
    transfer(m,0x88);
    m.tick(420000);
    if (packet(m,15)) return false;
    if (packet(m,4,{0xFF,1,0xFF,1,0xFF,1,0xFF,1,0xFF,1},true)!=16) return false;
    auto test = Printer::selfTest();
    if (test.count()!=1 || test.pixels().size()!=160*48 || test.pixels()[1400]!=0 ||
        test.pixels()[3840]==test.pixels()[3841]) return false;
    auto folder = testDirectory();
    if (folder.empty()) return false;
    bool ok = restoreTransfer(m,folder/"transfer");
    std::error_code ec;
    std::filesystem::remove(folder/"transfer",ec);
    std::filesystem::remove(folder,ec);
    return ok && !ec;
}

bool displayBusChecks() {
    Memory m(Bytes(32768));
    m.write(0xFEA0,0x55);
    if (m.read(0xFEA0) || m.read(0xFEFF)) return false;
    m.write(0xFF40,0x91);
    m.tick(456);
    m.write(0xFF0F,0);
    m.write(0xFF41,0);
    if (!(m.read(0xFF0F)&2) || m.read(0xFEA0)!=255) return false;
    m.tick(80);
    m.write(0xFF0F,0);
    m.write(0xFF41,0);
    if ((m.read(0xFF0F)&2) || m.read(0xFEFF)!=255) return false;
    m.tick(172);
    m.write(0xFF41,0);
    if (!(m.read(0xFF0F)&2) || m.read(0xFEFF)!=0) return false;
    PPU p;
    Interrupts irq;
    std::array<uint8_t,8192> vram{};
    std::array<uint8_t,160> oam{};
    vram[16] = 255;
    oam[0]=oam[156]=16;
    oam[1]=8;
    oam[157]=24;
    oam[2]=oam[158]=1;
    p.write(0xFF48,0xE4,irq);
    p.write(0xFF40,0x93,irq);
    p.tick(2,vram,oam,irq);
    oam[1]=40;
    p.tick(78,vram,oam,irq,0);
    p.tick(240,vram,oam,irq);
    const auto& pixels = p.framebuffer();
    if (pixels[0]!=0x88C070 || pixels[16]!=0xE0F8D0 || pixels[32]!=0xE0F8D0) return false;
    p.tick(136,vram,oam,irq);
    oam[1]=8;
    oam[20]=2;
    vram[35]=255;
    p.tick(80,vram,oam,irq);
    p.tick(240,vram,oam,irq,20);
    return pixels[160]==0x346856;
}
