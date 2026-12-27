#include "files.h"
#include <fstream>
#include <map>
#include <algorithm>
#include <random>
#include <string>
#include <cstdlib>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

fs::path executableDirectory() {
#ifdef _WIN32
    wchar_t name[32768];
    DWORD length = GetModuleFileNameW(nullptr, name, 32768);
    if (!length || length >= 32768) return {};
    return fs::path(name).parent_path();
#else
    return {};
#endif
}

fs::path dataDirectory() {
#ifdef _WIN32
    wchar_t home[32768];
    auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",home,32768);
    if (!length || length>=32768 || !fs::path(home).is_absolute()) return {};
    return fs::path(home) / "GameBoyEmulator";
#else
    const char* home = std::getenv("HOME");
    if (!home) return {};
    return fs::path(home) / ".gameboy-emulator";
#endif
}

bool importLegacy(const std::vector<fs::path>& sources, const fs::path& destination) try {
    if (destination.empty()) return false;
    fs::create_directories(destination);
    std::map<fs::path,fs::path> candidates;
    auto consider = [&](const fs::path& source, const fs::path& relative) {
        auto target = destination / relative;
        if (!fs::is_regular_file(source) || fs::is_symlink(source) || fs::exists(target)) return;
        auto& best = candidates[target];
        if (best.empty() || fs::last_write_time(source) > fs::last_write_time(best)) best = source;
    };
    for (const auto& root : sources) {
        if (root.empty()) continue;
        consider(root / "settings.cfg","settings.cfg");
        auto states = root / "states";
        if (!fs::is_directory(states) || fs::is_symlink(states)) continue;
        for (auto& entry : fs::directory_iterator(states)) {
            auto id = entry.path().filename().wstring();
            if (id.empty() || id.size()>20 || id.find_first_not_of(L"0123456789")!=std::wstring::npos ||
                entry.is_symlink() || !entry.is_directory()) continue;
            auto folder = fs::path("states") / id;
            for (int i=1; i<=10; ++i) {
                auto file = "slot"+std::to_string(i)+".gbstate";
                consider(entry.path()/file,folder/file);
            }
            for (auto file : {"battery.sav","clock.rtc"}) consider(entry.path()/file,folder/file);
        }
    }
    for (const auto& [target,source] : candidates) {
        fs::create_directories(target.parent_path());
        if (fs::copy_file(source,target,fs::copy_options::skip_existing))
            fs::last_write_time(target,fs::last_write_time(source));
    }
    return true;
} catch (const fs::filesystem_error&) {
    return false;
}

bool initializeStorage() {
    auto destination = dataDirectory();
    if (destination.empty()) return false;
    std::error_code error;
    fs::create_directories(destination,error);
    if (error) return false;
#ifdef _WIN32
    auto dir = executableDirectory();
    if (dir.empty()) return false;
    std::vector<fs::path> sources{dir};
    if (dir.filename()=="Debug" || dir.filename()=="Release") {
        sources.push_back(dir.parent_path() / (dir.filename()=="Debug" ? "Release" : "Debug"));
    }
    return importLegacy(sources,destination);
#else
    return true;
#endif
}


bool writeAtomic(const fs::path& path, const std::vector<uint8_t>& bytes) {
    if (path.empty()) return false;
    std::error_code error;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temp = path;
    temp += "." + std::to_string(std::random_device{}()) + ".tmp";
    std::ofstream file(temp, std::ios::binary);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    file.close();
    if (file) {
        fs::rename(temp, path, error);
        if (!error) return true;
    }
    fs::remove(temp, error);
    return false;
}
