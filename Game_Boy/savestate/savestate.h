#pragma once
#include "../cpu/cpu.h"
#include <filesystem>

struct DemoState {
    unsigned frame = 0;
    int spriteX = 32, spriteY = 56;
    int demoBank = 1, sound = 0;
    bool paused = false, dmaUpdates = true;
};

using SaveSlots = std::array<std::filesystem::path, 10>;
SaveSlots stateSlots(const CPU& cpu);
bool saveState(const std::filesystem::path& path, CPU& cpu, DemoState& demo);
bool loadState(const std::filesystem::path& path, CPU& cpu, DemoState& demo, bool multiplayer = false);
