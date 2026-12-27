#pragma once
#include <filesystem>
#include <vector>
#include <cstdint>

bool writeAtomic(const std::filesystem::path& path, const std::vector<uint8_t>& bytes);
std::filesystem::path dataDirectory();
std::filesystem::path executableDirectory();
bool initializeStorage();
bool importLegacy(const std::vector<std::filesystem::path>& sources, const std::filesystem::path& destination);
