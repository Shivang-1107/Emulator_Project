#pragma once
#include "../savestate/files.h"
#include <fstream>
#include <sstream>
#include <xinput.h>

struct Options {
    SpeedControl speed;
    int keys[3][8] = {
        {VK_RIGHT,VK_LEFT,VK_UP,VK_DOWN,'Z','X',VK_LSHIFT,VK_RETURN},
        {'D','A','W','S','Z','X','F','R'},
        {'L','J','I','K','N','M',VK_RSHIFT,VK_RETURN}
    };
    bool custom[2]{};
    int gain[2]{100,100};
    int master = 100, palette = 0, contrast = 100;
    bool mono = false, fps = true, background = true, integer = true, rumble = true;
    bool mute = false;
    bool validKey(int k) const {
        return (k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z') ||
               (k >= VK_LEFT && k <= VK_DOWN) || k == VK_LSHIFT || k == VK_RSHIFT ||
               k == VK_RETURN || k == VK_TAB || k == VK_BACK || (k >= VK_NUMPAD0 && k <= VK_NUMPAD9);
    }
    bool assign(int profile, int index, int key) {
        if (!validKey(key)) return false;
        for (int p = profile ? 1 : 0; p <= (profile ? 2 : 0); ++p)
            for (int i = 0; i < 8; i++)
                if ((p != profile || i != index) && keys[p][i] == key) return false;
        keys[profile][index] = key;
        custom[profile != 0] = true;
        return true;
    }
    bool save() const {
        auto dir = dataDirectory();
        if (dir.empty()) return false;
        std::ostringstream out;
        out << 1 << ' ' << master << ' ' << gain[0] << ' ' << gain[1] << ' ' << palette << ' '
            << contrast << ' ' << mono << ' ' << fps << ' ' << background << ' ' << integer
            << ' ' << rumble << ' ' << mute << ' ' << custom[0] << ' ' << custom[1];
        for (auto& group : keys) for (int key : group) out << ' ' << key;
        out << ' ' << speed.target << ' ' << speed.toggle;
        auto data = out.str();
        return writeAtomic(dir / "settings.cfg", {data.begin(), data.end()});
    }
    void load() {
        std::ifstream in(dataDirectory() / "settings.cfg");
        Options o;
        int version;
        if (!(in >> version >> o.master >> o.gain[0] >> o.gain[1] >> o.palette >> o.contrast
              >> o.mono >> o.fps >> o.background >> o.integer >> o.rumble >> o.mute
              >> o.custom[0] >> o.custom[1]) || version != 1) return;
        for (int value : {o.master,o.gain[0],o.gain[1]}) if (unsigned(value) > 100) return;
        if (unsigned(o.palette) > 2 || o.contrast < 50 || o.contrast > 150) return;
        for (auto& group : o.keys)
            for (int& k : group) if (!(in >> k) || !validKey(k)) return;
        int target;
        bool toggle;
        if (in >> target >> toggle) {
            o.speed.toggle = toggle;
            for (int rate : SpeedControl::choices) if (target == rate) o.speed.target = rate;
        }
        *this = o;
    }
};

static Options settings;
static const Options defaults;
static int editing = -1;

static int popup(HWND window, HMENU menu) {
    RECT area;
    GetClientRect(window, &area);
    POINT p{area.right/2, area.bottom/2};
    ClientToScreen(window, &p);
    int id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_CENTERALIGN | TPM_VCENTERALIGN,
                           p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    return id;
}

static std::wstring keyLabel(int k) {
    if (k == VK_RSHIFT) return L"Right Shift";
    if (k == VK_LSHIFT) return L"Left Shift";
    wchar_t name[64]{};
    auto scan = MapVirtualKeyW(k, MAPVK_VK_TO_VSC);
    if (k >= VK_LEFT && k <= VK_DOWN) scan |= 0x100;
    GetKeyNameTextW(scan << 16, name, 64);
    return name;
}

constexpr int builtInStartup=17, externalStartup=18;

static HMENU startupMenu() {
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_GRAYED,0,L"Applies to the next game you start");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING | (!externalBoot ? MF_CHECKED : 0),builtInStartup,L"Built-in (default)");
    AppendMenuW(menu,MF_STRING | (externalBoot ? MF_CHECKED : 0),externalStartup,L"Choose a startup file…");
    return menu;
}

static int settingsMenu(HWND window) {
    HMENU menu = CreatePopupMenu();
    auto item = [](HMENU m, int id, std::wstring name, bool checked = false) {
        AppendMenuW(m, MF_STRING | (checked ? MF_CHECKED : 0), id, name.c_str());
    };
    auto sub = [](HMENU m, const wchar_t* title) {
        HMENU s = CreatePopupMenu();
        AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(s), title);
        return s;
    };
    const wchar_t* labels[] = {L"Right",L"Left",L"Up",L"Down",L"A",L"B",L"Select",L"Start"};
    for (int group = 0; group < 2; group++) {
        auto controls = sub(menu, group ? L"Two-player keys" : L"Single-player keys");
        item(controls, 10 + group, L"Default", !settings.custom[group]);
        item(controls, 12 + group, L"Custom", settings.custom[group]);
        for (int p = group; p <= group * 2; p++) {
            auto m = sub(controls, p == 2 ? L"Edit Player 2" : L"Edit Player 1");
            for (int i = 0; i < 8; i++)
                item(m, 100 + p * 8 + i, std::wstring(labels[i]) + L"\t" + keyLabel(settings.keys[p][i]));
        }
    }
    auto display = sub(menu, L"Display");
    item(display,1,L"Show FPS",settings.fps);
    item(display,2,L"Integer scaling",settings.integer);
    item(display,3,L"Full screen    F11",fullscreen);
    item(display,4,L"Original green",settings.palette==0);
    item(display,5,L"Pocket grayscale",settings.palette==1);
    item(display,6,L"Amber",settings.palette==2);
    auto contrast = sub(display,L"Contrast");
    for (int n = 50; n <= 150; n += 25) item(contrast, 300+n, std::to_wstring(n)+L"%", settings.contrast==n);
    auto fast = sub(menu,L"Fast-forward    F5");
    for (int rate : SpeedControl::choices) item(fast,50+rate,std::to_wstring(rate)+L"×",settings.speed.target==rate);
    AppendMenuW(fast,MF_SEPARATOR,0,nullptr);
    item(fast,60,L"Hold",!settings.speed.toggle);
    item(fast,61,L"Toggle",settings.speed.toggle);
    auto sound = sub(menu,L"Audio");
    item(sound,7,L"Mono",settings.mono);
    item(sound,8,L"Mute    F10",settings.mute);
    for (int j=0; j<3; j++) {
        auto gain = sub(sound,j==0 ? L"Master" : j==1 ? L"Player 1" : L"Player 2");
        for (int n=0; n<=10; n++)
            item(gain,200+j*20+n,std::to_wstring(n*10)+L"%", (j ? settings.gain[j-1] : settings.master)==n*10);
    }
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(startupMenu()),L"Game startup\tF8");
    item(menu,9,L"Run in background",settings.background);
    item(menu,14,L"Controller vibration",settings.rumble);
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    item(menu,16,L"Open save folder");
    item(menu,15,L"Restore defaults");
    int id = popup(window,menu);
    for (int rate : SpeedControl::choices) if (id == 50+rate) settings.speed.target = rate;
    if (id == 60 || id == 61) settings.speed.toggle = id == 61;
    if (id == 1) settings.fps = !settings.fps;
    if (id == 2) settings.integer = !settings.integer;
    if (id >= 4 && id <= 6) settings.palette = id - 4;
    if (id == 7) settings.mono = !settings.mono;
    if (id == 8) settings.mute = !settings.mute;
    if (id == 9) settings.background = !settings.background;
    if (id >= 10 && id <= 13) settings.custom[id%2] = id >= 12;
    if (id == 14) settings.rumble = !settings.rumble;
    if (id == 15 && MessageBoxW(window,L"Restore default settings and keys?",L"Settings",MB_OKCANCEL)==IDOK) {
        settings = defaults;
        return builtInStartup;
    }
    if (id >= 100 && id < 124) editing = id-100;
    if (id >= 200 && id <= 250) {
        int j = (id-200)/20;
        (j ? settings.gain[j-1] : settings.master) = id%20 * 10;
        settings.mute = false;
    }
    if (id >= 350) settings.contrast = id-300;
    return id;
}
