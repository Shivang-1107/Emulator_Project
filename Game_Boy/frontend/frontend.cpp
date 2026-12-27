#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <cstdio>
#include <filesystem>
#include "../emulator/emulator.h"
#include <memory>
#include <algorithm>
#include <chrono>
#include <thread>
#include <string>
#include "frontend.h"
#include "audio.h"
#include "../savestate/savestate.h"

static DemoState demo;
static CPU* activeCPU = nullptr;
static ULONGLONG noticeUntil = 0;
static BootImage selectedBoot = builtInBoot();
static bool externalBoot = false;
static SaveSlots slots;
struct Notice : std::string {
    Notice& operator=(const std::string& message) {
        assign(message);
        noticeUntil=GetTickCount64()+4000;
        return *this;
    }
};
static Notice slotStatus;
static AudioOutput* output = nullptr;

static Memory* displayMemory = nullptr;
static bool fullscreen = false;
namespace fs = std::filesystem;
#include "options.h"
struct Partner {
    Memory memory{std::vector<uint8_t>{}};
    CPU cpu{memory};
    SaveSlots saves;
    fs::path path;
    DemoState state;
};
static std::unique_ptr<Partner> partner;
static bool focused = true;
static bool heldKeys[256]{};
static double fps = 0;
static bool advance = false;
static bool linked() { return displayMemory->linkPeer != nullptr; }
static void cable(bool connected) {
    displayMemory->linkPeer = connected ? &partner->memory : nullptr;
    if (partner) partner->memory.linkPeer = connected ? displayMemory : nullptr;
}
static void releaseButtons() {
    settings.speed.active = false;
    std::fill_n(heldKeys,256,false);
    for (int p = 0; p < (partner ? 2 : 1); p++) {
        auto& m = p ? partner->memory : *displayMemory;
        for (int i = 0; i < 8; i++) m.input().set(static_cast<Button>(i),false,m.interrupts());
        XINPUT_VIBRATION off{};
        XInputSetState(p,&off);
    }
}
static void pollButtons() {
    if (!focused) return;
    static const WORD buttons[] = {8,4,1,2,XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_B,XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_START};
    static const int extra[] = {'D','A','W','S',0,0,VK_RSHIFT,0};
    static ULONGLONG retry[2]{};
    for (int p = 0; p < (partner ? 2 : 1); ++p) {
        auto& m = p ? partner->memory : *displayMemory;
        XINPUT_STATE input{};
        if (GetTickCount64() >= retry[p]) {
            if (XInputGetState(p,&input) == ERROR_SUCCESS) {
                WORD strength = settings.rumble && m.cart().rumbling() ? 24000 : 0;
                XINPUT_VIBRATION v{strength,strength};
                XInputSetState(p,&v);
            } else retry[p] = GetTickCount64()+1200;
        }
        bool custom = settings.custom[partner != nullptr];
        auto& keys = (custom ? settings : defaults).keys[partner ? p+1 : 0];
        for (int i=0;i<8;i++) {
            bool down = heldKeys[keys[i]] || (!partner && !custom && extra[i] && heldKeys[extra[i]]) ||
                        (input.Gamepad.wButtons & buttons[i]);
            m.input().set(static_cast<Button>(i), down, m.interrupts());
        }
    }
}
static void savePreferences(HWND window) {
    if (!settings.save()) MessageBoxW(window,L"Could not write settings.cfg",L"Settings",MB_OK|MB_ICONERROR);
}
static void mixAudio(int speed) {
    static std::vector<int16_t> mix;
    auto& a = displayMemory->audio();
    auto& b = partner ? partner->memory.audio() : a;
    mix.resize(std::max(a.buffer().size(),b.buffer().size()));
    for (size_t i=0;i<mix.size();i++) {
        int sample = i<a.buffer().size() ? a.buffer()[i]*settings.gain[0] : 0;
        if (partner && i<b.buffer().size()) sample += b.buffer()[i]*settings.gain[1];
        mix[i] = static_cast<int16_t>(sample/(partner ? 200 : 100));
        if (settings.mono && (i&1)) mix[i-1] = mix[i] = (int(mix[i-1])+mix[i])/2;
    }
    output->play(mix,settings.mute ? 0 : settings.master,speed);
    a.consume();
    if (partner) b.consume();
}

static WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};

static void toggleScreen(HWND window) {
    if (!fullscreen) {
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if (!GetWindowPlacement(window, &placement) ||
            !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        auto& r = monitor.rcMonitor;
        SetWindowLongW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(window, &placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    }
    fullscreen = !fullscreen;
}

static bool flushBattery(HWND window) {
    auto& cart = displayMemory->cart();
    auto folder = slots[0].parent_path();
    if (partner && slots == partner->saves) {
        if (cart.saveSharedBattery(folder, partner->memory.cart())) return true;
    } else if (cart.saveBattery(folder) &&
               (!partner || partner->memory.cart().saveBattery(partner->saves[0].parent_path()))) return true;
    MessageBoxW(window, L"Could not write the battery save. Check free space and folder permissions.",
                L"Save failed", MB_OK | MB_ICONERROR);
    return false;
}

static void centeredText(HDC dc, int width, int y, const char* text) {
    SIZE size{};
    GetTextExtentPoint32A(dc, text, lstrlenA(text), &size);
    TextOutA(dc, (width - size.cx) / 2, y, text, lstrlenA(text));
}

#include "printer.h"

static bool chooseSlot(HWND window, bool saving) {
    output->clear();
    releaseButtons();
    bool second = false;
    if (partner) {
        HMENU players = CreatePopupMenu();
        if (!players) return false;
        AppendMenuW(players, MF_GRAYED, 0, saving ? L"Save which player?" : L"Load for which player?");
        AppendMenuW(players, MF_STRING, 1, L"Player &1");
        AppendMenuW(players, MF_STRING, 2, L"Player &2");
        int player = popup(window, players);
        if (!player) return false;
        second = player == 2;
    }
    auto& cpu = second ? partner->cpu : *activeCPU;
    auto& memory = second ? partner->memory : *displayMemory;
    auto& state = second ? partner->state : demo;
    const auto& paths = second ? partner->saves : slots;
    if (saving && memory.booting()) {
        slotStatus = "Wait for startup to finish";
        return false;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        slotStatus = "Menu unavailable";
        return false;
    }
    AppendMenuW(menu, MF_GRAYED, 0, saving ? L"Save to which slot?" : L"Load which slot?");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < paths.size(); i++) {
        std::error_code error;
        bool used = std::filesystem::exists(paths[i], error);
        std::wstring label = i == 9 ? L"State 1&0" : L"State &" + std::to_wstring(i + 1);
        if (error || paths[i].empty()) label += L"    (unavailable)";
        else if (!used) label += L"    (empty)";
        else {
            WIN32_FILE_ATTRIBUTE_DATA info{};
            FILETIME local{};
            SYSTEMTIME stamp{};
            if (GetFileAttributesExW(paths[i].c_str(), GetFileExInfoStandard, &info) &&
                FileTimeToLocalFileTime(&info.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &stamp)) {
                wchar_t date[40];
                swprintf_s(date, L"    %04d-%02d-%02d  %02d:%02d", stamp.wYear, stamp.wMonth, stamp.wDay, stamp.wHour, stamp.wMinute);
                label += date;
            } else label += L"    (saved)";
        }
        AppendMenuW(menu, MF_STRING, i + 1, label.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, paths.size()+1, L"Cancel");
    RECT rect;
    GetClientRect(window, &rect);
    POINT center{rect.right / 2, rect.bottom / 2};
    ClientToScreen(window, &center);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_CENTERALIGN |
        TPM_VCENTERALIGN, center.x, center.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice < 1 || choice > int(paths.size())) return false;

    const auto& path = paths[choice - 1];
    std::string label = (partner ? (second ? "P2 Slot " : "P1 Slot ") : "Slot ") + std::to_string(choice);
    std::error_code error;
    bool used = std::filesystem::exists(path, error);
    if (error || path.empty()) {
        slotStatus = label + " unavailable";
        return false;
    }
    if (saving) {
        if (used) {
            std::string question = "Replace the save in slot " + std::to_string(choice) + "?";
            if (MessageBoxA(window, question.c_str(), "Save state",
                MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return false;
        }
        if (!saveState(path, cpu, state)) {
            slotStatus = label + " save failed";
            return false;
        }
    } else {
        if (used && linked() && MessageBoxW(window, L"Loading one player will disconnect the cable. Finish any trades first. Continue?",
                L"Load state", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return false;
        if (used && !flushBattery(window)) return false;
        bool paused = demo.paused;
        if (!used || !loadState(path, cpu, state, partner != nullptr)) {
            slotStatus = label + (used ? " load failed" : " empty");
            return false;
        }
        if (partner) {
            cable(false);
            demo.paused = paused;
        }
        releaseButtons();
        seenPrints = 0;
    }
    slotStatus = label + (saving ? " saved at " : " loaded at ") +
        std::to_string(memory.graphics().frameCount());
    return true;
}

static bool confirmExit(HWND window, bool switching) {
    output->clear();
    releaseButtons();
    return MessageBoxW(window, L"Unsaved progress may be lost.",
        switching ? L"Switch games?" : L"Close game?",
        MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK && flushBattery(window);
}

static void chooseBoot(HWND window, int action) {
    output->clear();
    releaseButtons();
    if (action == builtInStartup) {
        selectedBoot = builtInBoot();
        externalBoot = false;
        return;
    }
    std::wstring filename(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.lpstrFilter = L"DMG boot ROM (*.bin;*.rom)\0*.bin;*.rom\0All files\0*.*\0\0";
    dialog.lpstrTitle = L"Choose a 256-byte Game Boy startup file (boot ROM)";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&dialog)) return;
    try {
        selectedBoot = readBoot(filename.c_str());
        externalBoot = true;
    } catch (const std::exception& error) {
        MessageBoxA(window, error.what(), "Cannot open boot ROM", MB_OK | MB_ICONERROR);
    }
}



static bool inLibrary = true;
static std::vector<fs::path> games;
static std::vector<fs::path> recentGames;
static fs::path currentGame;
static int selected = 0;
static int firstRow = 0;

static void addGame(const fs::path& path) {
    auto normalized = path.lexically_normal();
    for (const auto& game : games)
        if (_wcsicmp(game.c_str(), normalized.c_str()) == 0) return;
    games.push_back(normalized);
}

static void scanFolder(const fs::path& folder) {
    std::error_code error;
    fs::directory_iterator it(folder, error);
    while (!error && it != fs::directory_iterator{}) {
        auto ext = it->path().extension().wstring();
        if (it->is_regular_file(error) && (!_wcsicmp(ext.c_str(), L".gb") || !_wcsicmp(ext.c_str(), L".gbc")))
            addGame(it->path());
        it.increment(error);
    }
}

static void refreshGames() {
    fs::path previous;
    if (selected < int(games.size())) previous = games[selected];
    games.clear();
    std::error_code error;
    for (const auto& path : recentGames)
        if (fs::is_regular_file(path, error)) addGame(path);
    const auto recentCount = games.size();
    wchar_t executable[32768];
    DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (length && length < 32768) {
        auto dir = fs::path(executable).parent_path();
        scanFolder(dir / "roms");
        if (dir.filename()=="Debug" || dir.filename()=="Release")
            scanFolder(dir.parent_path().parent_path() / "roms");
    }
    auto cwd = fs::current_path(error);
    if (!error) scanFolder(cwd / "roms");

    std::sort(games.begin()+recentCount, games.end(), [](const auto& a, const auto& b) {
        return _wcsicmp(a.filename().c_str(), b.filename().c_str()) < 0;
    });
    auto found = std::find(games.begin(), games.end(), previous);
    selected = found == games.end() ? 0 : static_cast<int>(found - games.begin());
    firstRow = 0;
}

static void rememberGame(HWND window, const fs::path& path) {
    auto normalized = path.lexically_normal();
    auto same = [&](const fs::path& file) {
        return _wcsicmp(file.c_str(), normalized.c_str()) == 0;
    };
    recentGames.erase(std::remove_if(recentGames.begin(),recentGames.end(),same),recentGames.end());
    recentGames.insert(recentGames.begin(),normalized);
    std::string list;
    for (const auto& file : recentGames) list+=file.u8string()+"\n";
    if (!writeAtomic(dataDirectory()/"library.txt",{list.begin(),list.end()}))
        MessageBoxW(window,L"Could not remember the game order for next time.",L"Game library",MB_OK|MB_ICONWARNING);
}

static void launchGame(HWND window, const fs::path& path) {
    if (!inLibrary && !confirmExit(window, true)) return;
    try {
        slots = startGame(path, *activeCPU, *displayMemory, selectedBoot);
        currentGame = path;
        rememberGame(window,path);
        clearPrints();
        fps=0;
        demo = {};
        slotStatus.clear();
        inLibrary = false;
    } catch (const std::exception& error) {
        MessageBoxA(window, error.what(), "Cannot open ROM", MB_OK | MB_ICONERROR);
    }
}

#include "theme.h"
#include "gallery.h"
using theme::label;

static const uint32_t* screenPixels(Memory& m) {
    const auto& frame = m.graphics().framebuffer();
    const uint32_t* src = frame.data();
    static std::array<uint32_t,160*144> adjusted;
    if (settings.palette || settings.contrast!=100) {
        constexpr uint32_t colors[][4] = {{0xE0F8D0,0x88C070,0x346856,0x081820},
            {0xFFFFFF,0xAAAAAA,0x555555,0},{0xFFEDB0,0xF6AC47,0x94502A,0x271911}};
        uint32_t palette[4]{};
        for (int c=0;c<4;c++) for (int shift=0;shift<24;shift+=8) {
            int value=(colors[settings.palette][c]>>shift)&255;
            palette[c]|=std::clamp(128+(value-128)*settings.contrast/100,0,255)<<shift;
        }
        for (size_t i=0;i<frame.size();i++) adjusted[i]=palette[frame[i]==colors[0][0]?0:
            frame[i]==colors[0][1]?1:frame[i]==colors[0][2]?2:3];
        src=adjusted.data();
    }
    return src;
}

static void screenshot() {
    bool first=gallery::capture(slots,currentGame,screenPixels(*displayMemory),partner ? 1 : 0);
    bool second=!partner || gallery::capture(partner->saves,partner->path,screenPixels(partner->memory),2);
    if (first && second) slotStatus=partner ? "Both screenshots saved   Ctrl+G" : "Screenshot saved   Ctrl+G";
    else if (partner && first!=second) slotStatus=first ? "Only Player 1 saved" : "Only Player 2 saved";
    else slotStatus="Screenshot failed. Check disk space and folder access.";
}

static void openGallery(HWND window) {
    output->clear();
    releaseButtons();
    gallery::show();
    InvalidateRect(window,nullptr,FALSE);
}

struct LibraryLayout {
    int left, right, rows, bottom;
    explicit LibraryLayout(RECT area) {
        left = std::max(22, (int(area.right) - 680) / 2);
        right = area.right - left;
        bottom = area.bottom - 102;
        rows = std::max(1, (bottom-146)/70);
    }
    RECT row(int i) const { return {left,138+i*70,right,200+i*70}; }
    RECT browse() const { return {right-140,32,right,74}; }
    RECT refresh() const { return {left,bottom,left+(right-left)/3-5,bottom+38}; }
    RECT photos() const { return {left+(right-left)/3+4,bottom,right-(right-left)/3-4,bottom+38}; }
    RECT options() const { return {right-(right-left)/3+5,bottom,right,bottom+38}; }
    bool hit(POINT p) const {
        for (auto r : {browse(),refresh(),photos(),options()}) if (PtInRect(&r,p)) return true;
        for (int i=0; i<rows && firstRow+i<int(games.size()); ++i) {
            auto r=row(i);
            if (PtInRect(&r,p)) return true;
        }
        return false;
    }
};

static void drawLibrary(HDC dc, RECT area) {
    using namespace theme;
    LibraryLayout layout(area);
    firstRow = std::clamp(firstRow,std::max(0,selected-layout.rows+1),
                           std::min(selected,std::max(0,int(games.size())-layout.rows)));
    int x=layout.left, end=layout.right;
    box(dc,area,canvas);
    cartridge(dc,x,37,accent,ink);
    label(dc,{x+44,25,end-150,78},L"Game library",text,32,true);
    button(dc,layout.browse(),L"Open game   F1",true);
    box(dc,{x,92,end,93},line);
    label(dc,{x,97,end-100,133},L"MY GAMES",muted,13,true);
    auto count = games.empty() ? L"0 games" : std::to_wstring(selected+1)+L"  /  "+std::to_wstring(games.size());
    label(dc,{end-100,97,end,133},count,muted,14,false,DT_RIGHT);
    if (games.empty()) {
        int y=(138+layout.bottom)/2;
        label(dc,{x,y-43,end,y-6},L"Open your first game",text,22,true,DT_CENTER);
        label(dc,{x,y-4,end,y+28},L"Choose a .gb or Game Boy-compatible .gbc file.",muted,16,false,DT_CENTER);
    }
    for (int i=0;i<layout.rows && firstRow+i<int(games.size());++i) {
        int index=firstRow+i;
        const auto& path=games[index];
        RECT row=layout.row(i);
        bool active=selected==index;
        box(dc,row,active ? accent : PtInRect(&row,pointer) ? hover : panel,9);
        auto color=active ? ink : text;
        auto detail=active ? RGB(51,83,50) : muted;
        cartridge(dc,x+18,row.top+14,detail,active ? accent : panel);
        label(dc,{x+64,row.top+4,end-90,row.top+36},title(path),color,19,true);
        label(dc,{x+64,row.top+31,end-90,row.bottom-4},path.filename().wstring(),detail,14);
        label(dc,{end-88,row.top,end-20,row.bottom},active ? L"Play  ›" : L"›",color,17,true,DT_RIGHT);
    }
    button(dc,layout.refresh(),L"Refresh   F5");
    button(dc,layout.photos(),L"Gallery   Ctrl+G");
    button(dc,layout.options(),L"Settings   F4");
    label(dc,{x,layout.bottom+48,end,area.bottom-10},L"↑ ↓   Select       Enter   Play       F11   Full screen",muted,14,false,DT_CENTER);
}


static fs::path selectROM(HWND window) {
    output->clear();
    releaseButtons();
    std::wstring filename(32768, L'\0');
    static std::wstring folder;
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.lpstrFilter = L"Game Boy ROMs (*.gb, *.gbc)\0*.gb;*.gbc\0\0";
    dialog.lpstrInitialDir = folder.empty() ? nullptr : folder.c_str();
    dialog.lpstrTitle = L"Open Game Boy game";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError()) slotStatus = "Could not open file picker";
        return {};
    }
    fs::path path(filename.c_str());
    folder = path.parent_path().wstring();
    return path;
}

static void openGame(HWND window) {
    auto path=selectROM(window);
    if (path.empty()) return;
    launchGame(window,path);
}

static void secondPlayer(HWND window) {
    if (displayMemory->printer) {
        slotStatus = "Disconnect printer with F9 first";
        return;
    }
    output->clear();
    releaseButtons();
    if (partner) {
        if (MessageBoxW(window,L"Close Player 2 and disconnect? Unsaved progress may be lost.",
                        L"Player 2",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK || !flushBattery(window)) return;
        cable(false);
        partner.reset();
        slotStatus.clear();
        return;
    }
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"Same game · shared battery and states");
    AppendMenuW(menu,MF_STRING,2,L"Browse for another game…");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    for (size_t i=0;i<games.size();i++) AppendMenuW(menu,MF_STRING,i+3,games[i].filename().c_str());
    int choice=popup(window,menu);
    if (!choice) return;
    fs::path path = choice==1 ? currentGame : choice==2 ? selectROM(window) : games[choice-3];
    if (path.empty() || !flushBattery(window)) return;
    try {
        auto next=std::make_unique<Partner>();
        next->path=path;
        next->saves=startGame(path,next->cpu,next->memory,selectedBoot);
        rememberGame(window,path);
        partner=std::move(next);
        slotStatus.clear();
    } catch (const std::exception& e) {
        MessageBoxA(window,e.what(),"Cannot open Player 2",MB_OK|MB_ICONERROR);
    }
}
static void toggleCable(HWND window) {
    output->clear();
    releaseButtons();
    if (!partner) { slotStatus="F2 opens Player 2 first"; return; }
    if (linked()) {
        bool busy = (displayMemory->serialPort().read(0xFF02) | partner->memory.serialPort().read(0xFF02)) & 128;
        if (MessageBoxW(window,busy ? L"Transfer active. Disconnecting could lose data. Disconnect?" :
            L"Finish trades and matches first. Disconnect the cable?", L"Link cable", MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)==IDOK)
            cable(false);
        return;
    }
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"Connect now");
    AppendMenuW(menu,MF_STRING,2,L"Restart both with cable connected…");
    int choice=popup(window,menu);
    if (!choice) return;
    if (choice==2) {
        if (MessageBoxW(window,L"Restart both games? Unsaved progress may be lost.",L"Restart",
                         MB_OKCANCEL|MB_ICONWARNING|MB_DEFBUTTON2)!=IDOK || !flushBattery(window)) return;
        try {
            auto first=std::make_unique<Partner>();
            auto next=std::make_unique<Partner>();
            next->path=partner->path;
            first->saves=startGame(currentGame,first->cpu,first->memory,selectedBoot);
            next->saves=startGame(next->path,next->cpu,next->memory,selectedBoot);
            *displayMemory=std::move(first->memory);
            activeCPU->reset();
            slots=first->saves;
            partner=std::move(next);
            demo={};
        } catch (const std::exception& e) {
            MessageBoxA(window,e.what(),"Restart failed",MB_OK|MB_ICONERROR);
            return;
        }
    }
    cable(true);
    slotStatus.clear();
}

struct BackBuffer {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    int width = 0, height = 0;
    HDC resize(HDC target, int w, int h) {
        if (!dc) dc = CreateCompatibleDC(target);
        if (!dc) return nullptr;
        if (w != width || h != height) {
            auto next = CreateCompatibleBitmap(target, w, h);
            if (!next) return nullptr;
            auto old = SelectObject(dc, next);
            if (!bitmap) original = old;
            else DeleteObject(bitmap);
            bitmap = next;
            width = w;
            height = h;
        }
        return dc;
    }
    ~BackBuffer() {
        if (original) SelectObject(dc, original);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
};

static void gameActions(HWND window) {
    output->clear();
    releaseButtons();
    HMENU menu=CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu,partner ? MF_GRAYED : MF_STRING,VK_F1,L"Open another ROM…\tF1");
    AppendMenuW(menu,MF_STRING,VK_F2,partner ? L"Close Player 2\tF2" : L"Add Player 2…\tF2");
    if (partner) AppendMenuW(menu,MF_STRING,VK_F3,L"Link cable\tF3");
    else AppendMenuW(menu,MF_STRING,VK_F9,L"Game Boy Printer\tF9");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,VK_F10,settings.mute ? L"Unmute\tF10" : L"Mute\tF10");
    AppendMenuW(menu,MF_STRING,VK_F11,fullscreen ? L"Windowed mode\tF11" : L"Full screen\tF11");
    AppendMenuW(menu,MF_STRING,1,L"Keyboard shortcuts");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,VK_ESCAPE,L"Back to library\tEsc");
    int action=popup(window,menu);
    if (action==1) {
        MessageBoxW(window,L"Move     Arrow keys or WASD\nA / B     Z / X\nSelect / Start     Shift / Enter\n\n"
            L"Space     Pause or resume\nPeriod     Advance one frame while paused\n"
            L"F4     Settings and key bindings\nF5     Fast-forward\nF6 / F7     Save or load a state\n"
            L"F2 / F3     Player 2 and link cable\nF9     Printer\nF10     Mute\n+ / −     Volume\n"
            L"F12     Screenshot\nCtrl+G     Gallery\nF11     Full screen\nEsc     Return to library",L"Default shortcuts",MB_OK);
    } else if (action) SendMessageW(window,WM_KEYDOWN,action,0);
}

static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM key, LPARAM data) {
    if (message==WM_TIMER && key==1 && GetTickCount64()>=noticeUntil) {
        KillTimer(window,1);
        slotStatus.clear();
        InvalidateRect(window,nullptr,FALSE);
        return 0;
    }
    if (message==WM_MOUSELEAVE) {
        theme::pointer={-1,-1};
        InvalidateRect(window,nullptr,FALSE);
    }
    if (gallery::open()) {
        if (message==WM_CLOSE) {
            gallery::view=gallery::View::closed;
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if (message==WM_KEYDOWN || message==WM_KEYUP || message==WM_MOUSEMOVE ||
            message==WM_LBUTTONDOWN || message==WM_MOUSEWHEEL) {
            gallery::handle(window,message,key,data);
            return 0;
        }
    }
    if (!previewing && editing<0 && (message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN)) {
        RECT rect{};
        GetClientRect(window,&rect);
        POINT point{LOWORD(data),HIWORD(data)};
        theme::GameBar bar{int(rect.right),int(rect.bottom)};
        RECT settingsButton{rect.right-116,9,rect.right-18,46};
        bool overSettings=!inLibrary && PtInRect(&settingsButton,point);
        if (message==WM_MOUSEMOVE) {
            theme::pointer=point;
            TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT),TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            bool hot=inLibrary ? LibraryLayout(rect).hit(point) : overSettings || bar.hit(point)>=0;
            SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(hot ? 32649 : 32512)));
            if (inLibrary || demo.paused) InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if (!inLibrary) {
            int action=bar.hit(point);
            if (overSettings) SendMessageW(window,WM_KEYDOWN,VK_F4,0);
            else if (action==5) gameActions(window);
            else if (action==4) openGallery(window);
            else if (action>=0) {
                constexpr int keys[]={VK_SPACE,VK_F6,VK_F7,VK_F12};
                SendMessageW(window,WM_KEYDOWN,keys[action],0);
            }
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
    }
    if (key==VK_F10 && message==WM_SYSKEYDOWN) message=WM_KEYDOWN;
    if (key==VK_F10 && message==WM_SYSKEYUP) return 0;
    if (message==WM_SETFOCUS) focused=true;
    if (message==WM_KILLFOCUS) { focused=false; output->clear(); }
    if (message==WM_KEYDOWN || message==WM_KEYUP) {
        if (!inLibrary && editing < 0 && key == VK_F9) {
            if (message == WM_KEYDOWN && !(data & (1LL<<30))) printerMenu(window);
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if (previewing) {
            if (key == VK_ESCAPE && message == WM_KEYDOWN && !(data & (1LL<<30))) {
                previewing = false;
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        }
        if (key==VK_SHIFT) key=MapVirtualKeyA((data>>16)&255,MAPVK_VSC_TO_VK_EX);
        if (editing>=0) {
            if (message==WM_KEYDOWN && !(data & (1LL<<30))) {
                if (key==VK_ESCAPE) editing=-1;
                else if (settings.assign(editing/8,editing%8,int(key))) {
                    editing=-1;
                    savePreferences(window);
                } else MessageBoxW(window,L"Key already assigned or reserved. Choose another key.",L"Controls",MB_OK);
                InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        }
        if (message==WM_KEYDOWN && !(data & (1LL<<30))) {
            if (key=='G' && (GetKeyState(VK_CONTROL)&0x8000)) openGallery(window);
            else if (key==VK_F12 && !inLibrary) screenshot();
            else if (key==VK_F4 || key==VK_F8) {
                output->clear();
                releaseButtons();
                int action=key==VK_F8 ? popup(window,startupMenu()) : settingsMenu(window);
                if (action==builtInStartup || action==externalStartup) chooseBoot(window,action);
                if (action==3) toggleScreen(window);
                if (action==16) ShellExecuteW(window,L"open",dataDirectory().c_str(),nullptr,nullptr,SW_SHOW);
                if (key==VK_F4 && action) savePreferences(window);
            } else if (key==VK_F11) toggleScreen(window);
            else if (key==VK_F10 || key==VK_OEM_PLUS || key==VK_OEM_MINUS || key==VK_ADD || key==VK_SUBTRACT) {
                if (key==VK_F10) settings.mute=!settings.mute;
                else {
                    settings.master=std::clamp(settings.master+((key==VK_OEM_PLUS || key==VK_ADD)?10:-10),0,100);
                    settings.mute=false;
                }
                output->clear();
                savePreferences(window);
            } else if (!inLibrary && key==VK_F2) secondPlayer(window);
            else if (!inLibrary && key==VK_F3) toggleCable(window);
            else goto normal;
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
    }
normal:
    if (message == WM_CLOSE) {
        editing=-1;
        if (inLibrary) {
            DestroyWindow(window);
            return 0;
        }
        if (confirmExit(window, false)) {
            clearPrints();
            cable(false);
            partner.reset();
            inLibrary = true;
            refreshGames();
            for (int i = 0; i < int(games.size()); i++)
                if (_wcsicmp(games[i].c_str(), currentGame.c_str()) == 0) selected = i;
            currentGame.clear();
            slotStatus.clear();
            slots = {};
            demo = {};
            *displayMemory = Memory({});
            activeCPU->reset();
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (message == WM_KILLFOCUS) { releaseButtons(); InvalidateRect(window, nullptr, FALSE); return 0; }
    if (message == WM_GETMINMAXINFO) {
        auto bounds = reinterpret_cast<MINMAXINFO*>(data);
        bounds->ptMinTrackSize = {490, 490};
        return 0;
    }
    if (inLibrary && (message == WM_KEYDOWN || message == WM_KEYUP ||
        message == WM_LBUTTONDOWN || message == WM_MOUSEWHEEL)) {
        if (message == WM_KEYUP) return 0;
        RECT area;
        GetClientRect(window, &area);
        LibraryLayout layout(area);
        if (message == WM_LBUTTONDOWN) {
            POINT point{LOWORD(data), HIWORD(data)};
            auto browse = layout.browse(), refresh = layout.refresh();
            auto options=layout.options(), photos=layout.photos();
            if (PtInRect(&options,point)) SendMessageW(window,WM_KEYDOWN,VK_F4,0);
            else if (PtInRect(&photos,point)) openGallery(window);
            else if (PtInRect(&browse, point)) openGame(window);
            else if (PtInRect(&refresh, point)) refreshGames();
            else for (int i = 0; i < layout.rows && firstRow + i < int(games.size()); i++) {
                auto row = layout.row(i);
                if (PtInRect(&row, point)) {
                    selected = firstRow + i;
                    launchGame(window, games[selected]);
                    break;
                }
            }
        } else if (message == WM_MOUSEWHEEL || key == VK_UP || key == VK_DOWN) {
            bool up = message == WM_MOUSEWHEEL ? GET_WHEEL_DELTA_WPARAM(key) > 0 : key == VK_UP;
            selected = std::clamp(selected + (up ? -1 : 1), 0, std::max(0, int(games.size()) - 1));
        } else if (!(data & (1LL << 30))) {
            if (key == VK_RETURN && !games.empty()) launchGame(window, games[selected]);
            if (key == VK_F1) openGame(window);
            if (key == VK_F5) refreshGames();
            if (key == VK_ESCAPE) DestroyWindow(window);
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_KEYDOWN && key == VK_RETURN && (data & (1LL << 30))) return 0;
    if ((message==WM_KEYUP || message==WM_KEYDOWN) && key<256 && key!=VK_SPACE && key!=VK_ESCAPE) {
        if (key == VK_F5 && (message == WM_KEYUP || !(data & (1LL << 30))))
            settings.speed.key(message == WM_KEYDOWN);
        heldKeys[key]=message==WM_KEYDOWN;
        pollButtons();
    }
    if (message == WM_KEYDOWN) {
        if (partner && key==VK_F1) {
            slotStatus="Close Player 2 before switching games";
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if (key == VK_F1 && !(data & (1LL << 30))) {
            openGame(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (!currentGame.empty() && key >= VK_F2 && key <= VK_F5) return 0;
        if ((key == VK_F6 || key == VK_F7) && !(data & (1LL << 30))) {
            chooseSlot(window, key == VK_F6);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (key == VK_ESCAPE && !(data & (1LL << 30))) {
            SendMessageW(window, WM_CLOSE, 0, 0);
            return 0;
        }
        if (key == VK_OEM_PERIOD && demo.paused && !(data & (1LL << 30))) advance = true;
        if (key == VK_SPACE && !(data & (1LL << 30))) {
            demo.paused = !demo.paused; output->clear();
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    if (message == WM_SIZE) { InvalidateRect(window, nullptr, FALSE); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        HDC windowDC = BeginPaint(window, &paint);
        RECT area;
        GetClientRect(window, &area);
        if (area.right <= 0 || area.bottom <= 0) {
            EndPaint(window, &paint);
            return 0;
        }
        static BackBuffer buffer;
        HDC dc = buffer.resize(windowDC, area.right, area.bottom);
        if (!dc) {
            EndPaint(window, &paint);
            return 0;
        }
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(220, 240, 220));
        if (gallery::open()) {
            gallery::draw(dc,area);
        } else if (inLibrary) {
            drawLibrary(dc, area);
        } else if (previewing) {
            showPrint(dc,area);
        } else {
            using namespace theme;
            box(dc,area,canvas);
            int width=area.right, height=area.bottom;
            GameBar bar{width,height};
            auto name=title(currentGame);
            if (partner) name+=L"   /   "+title(partner->path);
            label(dc,{20,4,width-212,52},name,text,20,true);
            button(dc,{width-116,9,width-18,46},L"Settings");
            std::wstring status=demo.paused ? L"Paused" : displayMemory->booting() ? L"Starting" :
                settings.speed.speed()>1 ? std::to_wstring(settings.speed.target)+L"×  Fast" : L"Playing";
            label(dc,{width-210,4,width-126,52},status,accent,16,true,DT_RIGHT);
            box(dc,{0,54,width,height-100},RGB(0,0,0));
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = 160;
            info.bmiHeader.biHeight = -144;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            double scale = std::min((area.right-32.0-(partner ? 14 : 0))/(partner ? 320 : 160),
                                    std::max(1.0,area.bottom-154.0)/144);
            if (settings.integer && scale >= 1) scale = int(scale);
            int w = int(160*scale), h = int(144*scale);
            int x = (area.right-(partner ? 2*w+14 : w))/2;
            int y = 54+(area.bottom-154-h)/2;
            SetStretchBltMode(dc,COLORONCOLOR);
            for (int player=0; player<(partner ? 2 : 1); player++) {
                auto& m = player ? partner->memory : *displayMemory;
                const auto* src=screenPixels(m);
                StretchDIBits(dc,x+player*(w+14),y,w,h,0,0,160,144,src,&info,DIB_RGB_COLORS,SRCCOPY);
            }
            std::wstring infoText;
            if (settings.fps) {
                wchar_t rate[32];
                swprintf_s(rate,L"%.1f FPS   ",demo.paused ? 0.0 : fps);
                infoText=rate;
            }
            if (partner) infoText+=linked() ? L"Linked   " : L"Unlinked   ";
            if (displayMemory->printer) infoText+=displayMemory->printer->printing() ? L"Printing   " : L"Printer   ";
            infoText+=!output->ready() ? L"No audio" : settings.mute ? L"Muted" : L"Volume "+std::to_wstring(settings.master)+L"%";
            if (!slotStatus.empty() && GetTickCount64()<noticeUntil) {
                infoText=std::wstring(slotStatus.begin(),slotStatus.end());
                if (demo.paused) SetTimer(window,1,250,nullptr);
            }
            label(dc,{18,height-99,width-18,height-56},infoText,muted,15,false,DT_CENTER);
            button(dc,bar.item(0),demo.paused ? L"Resume" : L"Pause");
            button(dc,bar.item(1),L"Save   F6");
            button(dc,bar.item(2),L"Load   F7");
            button(dc,bar.item(3),width<620 ? L"Capture" : L"Screenshot");
            button(dc,bar.item(4),L"Gallery");
            button(dc,bar.item(5),L"More   ⋯");
        }
        if (editing>=0) {
            RECT prompt{0,0,area.right,66};
            theme::box(dc,prompt,RGB(15,42,34));
            label(dc,prompt,L"Press a new key   ·   Esc cancels",RGB(204,250,197),18,true,DT_CENTER);
        }
        BitBlt(windowDC, 0, 0, area.right, area.bottom, dc, 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcA(window, message, key, data);
}

class FastFrameTimer {
    HANDLE timer = CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                          TIMER_MODIFY_STATE | SYNCHRONIZE);
public:
    ~FastFrameTimer() { if (timer) CloseHandle(timer); }
    void wait(std::chrono::steady_clock::time_point deadline) {
        auto remaining = deadline - std::chrono::steady_clock::now();
        LARGE_INTEGER due{};
        due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count()/100;
        if (due.QuadPart >= 0) return;
        if (timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))
            WaitForSingleObject(timer,INFINITE);
        else std::this_thread::sleep_until(deadline);
    }
};

int runDisplay(Memory& memory) {
    if (!initializeStorage()) {
        MessageBoxW(nullptr,L"Could not prepare saves in %LOCALAPPDATA%\\GameBoyEmulator. Check folder access and available space.",L"Game Boy Emulator",MB_ICONERROR);
        return 1;
    }
    settings.load();
    // Windows needs the reader closed before rememberGame replaces library.txt.
    {
        std::ifstream library(dataDirectory()/"library.txt");
        for (std::string line; std::getline(library,line);) {
            if (line.empty() || line.size()>131072) continue;
            try { recentGames.push_back(fs::u8path(line).lexically_normal()); }
            catch (const std::exception&) {}
        }
    }
    refreshGames();
    AudioOutput audioOutput; output = &audioOutput;
    CPU cpu(memory);
    activeCPU = &cpu;
    displayMemory = &memory;
    unsigned autosave = 0;
    HINSTANCE instance = GetModuleHandleA(nullptr);
    WNDCLASSEXA windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    auto icon = [instance](int width, int height) {
        return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON,
            GetSystemMetrics(width), GetSystemMetrics(height), LR_SHARED));
    };
    windowClass.hIcon = icon(SM_CXICON, SM_CYICON);
    windowClass.hIconSm = icon(SM_CXSMICON, SM_CYSMICON);
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = "GameBoyDisplay";
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassExA(&windowClass)) return 1;
    RECT desktop{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&desktop,0);
    RECT size{0, 0, 690, std::clamp(desktop.bottom-desktop.top-90,480L,768L)};
    AdjustWindowRect(&size, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowA(windowClass.lpszClassName, "Game Boy Emulator",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left,
        size.bottom - size.top, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, SW_SHOW);
    auto nextFrame = std::chrono::steady_clock::now();
    FastFrameTimer fastTimer;
    constexpr auto period = std::chrono::nanoseconds(70224LL * 1000000000 / 4194304);
    auto nextDraw=nextFrame;
    auto sampleTime=nextFrame;
    unsigned frameTotal=0;
    while (true) {
        MSG message{};
        while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return 0;
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
        int speed = focused && !demo.paused ? settings.speed.speed() : 1;
        bool fast = speed > 1;
        bool step = advance && demo.paused;
        advance = false;
        if (!inLibrary && !previewing && !gallery::open() && (!demo.paused || step) && editing<0 && (focused || settings.background)) {
            pollButtons();
            if (!step && output->full()) {
                if (fast) fastTimer.wait(std::chrono::steady_clock::now()+std::chrono::milliseconds(1));
                else std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            unsigned before=memory.graphics().frameCount();
            if (partner) runLinkedFrame(cpu,demo.frame,partner->cpu,partner->state.frame);
            else runGameFrame(cpu,demo.frame);
            if (memory.printer && memory.printer->count() != seenPrints) {
                seenPrints = memory.printer->count();
                lastPrint = memory.printer->pixels();
                slotStatus = "Print ready";
            }
            frameTotal+=memory.graphics().frameCount()-before;
            auto time=std::chrono::steady_clock::now();
            double elapsed=std::chrono::duration<double>(time-sampleTime).count();
            if (elapsed>=0.5) {
                fps=frameTotal/elapsed;
                frameTotal=0;
                sampleTime=time;
            }
            if (cpu.isLocked() || (partner && partner->cpu.isLocked())) {
                demo.paused = true;
                slotStatus = "CPU stopped - load a state or open a ROM";
            }
            if (step) {
                memory.audio().consume();
                if (partner) partner->memory.audio().consume();
            } else mixAudio(speed);
            if (++autosave >= 300) {
                autosave = 0;
                if (!flushBattery(window)) {
                    demo.paused = true;
                    output->clear();
                }
            }
            if (!fast || time >= nextDraw || demo.paused) {
                InvalidateRect(window, nullptr, FALSE);
                nextDraw = fast ? std::max(nextDraw + period, time) : time;
            }
            if (!fast && !step && output->needsAudio() && !cpu.isStopped() && !cpu.isLocked()) {
                nextFrame = std::chrono::steady_clock::now();
                continue;
            }
        } else { sampleTime=std::chrono::steady_clock::now(); frameTotal=0; }
        if (fast) {
            nextFrame += period / speed;
            auto now = std::chrono::steady_clock::now();
            if (nextFrame + period < now) nextFrame = now;
            fastTimer.wait(nextFrame);
            continue;
        }
        nextFrame += std::chrono::microseconds(16743);
        auto now = std::chrono::steady_clock::now();
        if (nextFrame < now) nextFrame = now;
        std::this_thread::sleep_until(nextFrame);
    }
}
