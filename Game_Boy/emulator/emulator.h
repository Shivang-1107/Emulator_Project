#pragma once
#include "../savestate/savestate.h"

SaveSlots startGame(const std::filesystem::path& path, CPU& cpu, Memory& memory,
                    const BootImage& boot, bool persistent = true);
void runGameFrame(CPU& cpu, unsigned& carry);
void runLinkedFrame(CPU& a, unsigned& first, CPU& b, unsigned& second);
