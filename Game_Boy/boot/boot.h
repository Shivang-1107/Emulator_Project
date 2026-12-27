#pragma once
#include <array>
#include <cstdint>
#include <filesystem>

using BootImage = std::array<uint8_t, 256>;
BootImage builtInBoot();
BootImage readBoot(const std::filesystem::path& path);
