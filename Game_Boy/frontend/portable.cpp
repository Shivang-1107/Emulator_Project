#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "../emulator/emulator.h"
#include "speed.h"
#include "../savestate/files.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

struct Player {
    Memory memory{std::vector<uint8_t>{}};
    CPU cpu{memory};
    DemoState state;
    SaveSlots slots;
    SDL_Texture* texture = nullptr;
    SDL_GameController* pad = nullptr;

    ~Player() {
        if (pad) SDL_GameControllerClose(pad);
        if (texture) SDL_DestroyTexture(texture);
    }

    bool flush() {
        return memory.cart().saveBattery(slots[0].parent_path());
    }

    void input(int player, bool focus) {
        static const SDL_Scancode keys[][8] = {
            {SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
             SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RETURN},
            {SDL_SCANCODE_L, SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K,
             SDL_SCANCODE_N, SDL_SCANCODE_M, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RETURN},
            {SDL_SCANCODE_D, SDL_SCANCODE_A, SDL_SCANCODE_W, SDL_SCANCODE_S,
             SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_F, SDL_SCANCODE_R}
        };
        static const SDL_GameControllerButton buttons[] = {
            SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
            SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
            SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
            SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START
        };
        auto keyboard = SDL_GetKeyboardState(nullptr);
        for (int i = 0; i < 8; i++) {
            bool held = keyboard[keys[player][i]] || (pad && SDL_GameControllerGetButton(pad, buttons[i]));
            memory.input().set(static_cast<Button>(i), focus && held, memory.interrupts());
        }
        if (pad && memory.cart().rumbling()) SDL_GameControllerRumble(pad, 24000, 24000, 50);
    }
};

static bool confirm(SDL_Window* window, const char* question) {
    SDL_MessageBoxButtonData keys[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK"}
    };
    SDL_MessageBoxData message{SDL_MESSAGEBOX_WARNING, window, "Game Boy Emulator", question, 2, keys, nullptr};
    int choice = 0;
    return SDL_ShowMessageBox(&message, &choice) == 0 && choice == 1;
}

static int play(SDL_Window* window, SDL_Renderer* renderer, SDL_AudioDeviceID audio,
                int count, char** paths) {
    Player players[2];
    auto& one = players[0];
    auto& two = players[1];
    for (int i = 0; i < count; i++) {
        auto& p = players[i];
        p.slots = startGame(std::filesystem::u8path(paths[i]), p.cpu, p.memory, builtInBoot());
        p.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, 160, 144);
        if (!p.texture) throw std::runtime_error(SDL_GetError());
    }
    if (count == 2) {
        one.memory.linkPeer = &two.memory;
        two.memory.linkPeer = &one.memory;
    }
    auto flush = [&]() {
        if (count == 2 && one.slots == two.slots) {
            if (one.memory.cart().saveSharedBattery(one.slots[0].parent_path(), two.memory.cart())) return true;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Save failed", "Cannot write shared battery save.", window);
            return false;
        }
        for (int i = 0; i < count; i++) {
            if (!players[i].flush()) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Save failed", "Cannot write battery save.", window);
                return false;
            }
        }
        return true;
    };
    SDL_RenderSetLogicalSize(renderer, count * 160 + (count-1)*4, 144);
    SDL_SetWindowMinimumSize(window, count * 160, 144);
    unsigned frames = 0;
    int menu = 0, target = 0;
    bool advance = false, redraw = false;
    bool mute = false, full = false;
    SpeedControl control;
    PlaybackRate rate;
    Tempo tempo;
    int volume = 100;
    std::string title = count == 1 ? "Game Boy Emulator" : "Game Boy Emulator - Local link";
    std::string status;
    auto next = SDL_GetPerformanceCounter();
    auto nextDraw = next;
    auto interval = SDL_GetPerformanceFrequency() * 70224 / 4194304;
    if (audio) SDL_PauseAudioDevice(audio, 0);
    std::vector<int16_t> output;
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_CONTROLLERDEVICEADDED) {
                for (int i = 0; i < count; i++) if (!players[i].pad) {
                    players[i].pad = SDL_GameControllerOpen(event.cdevice.which);
                    break;
                }
            }
            if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (auto& p : players) if (p.pad && !SDL_GameControllerGetAttached(p.pad)) {
                    SDL_GameControllerClose(p.pad);
                    p.pad = nullptr;
                }
            }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                control.active = false;
            if (event.type == SDL_KEYUP && event.key.keysym.sym == SDLK_F5) control.key(false);
            if (event.type != SDL_QUIT && (event.type != SDL_KEYDOWN || event.key.repeat)) continue;
            auto key = event.type == SDL_QUIT ? SDLK_ESCAPE : event.key.keysym.sym;
            if (key == SDLK_F5 && !menu) { control.key(true); continue; }
            if (key == SDLK_F4) {
                menu = menu == 3 ? 0 : 3;
                control.active = false;
                tempo.reset();
                rate.reset();
                if (audio) SDL_ClearQueuedAudio(audio);
                continue;
            }
            if (menu == 3 && event.type != SDL_QUIT) {
                if (key == SDLK_t) control.toggle = !control.toggle;
                for (int n : SpeedControl::choices) if (key == SDLK_0+n) control.target = n;
                if (key == SDLK_ESCAPE || key == SDLK_RETURN) menu = 0;
                continue;
            }
            if (key == SDLK_ESCAPE || key == SDLK_SPACE || key == SDLK_F6 || key == SDLK_F7 || key == SDLK_F10) {
                tempo.reset();
                rate.reset();
            }
            if (audio && (key == SDLK_ESCAPE || key == SDLK_SPACE || key == SDLK_F6 || key == SDLK_F7 || key == SDLK_F10)) SDL_ClearQueuedAudio(audio);
            if (key == SDLK_ESCAPE) {
                if (menu && event.type != SDL_QUIT) menu = 0;
                else if (confirm(window, "Close this session? Unsaved progress may be lost.") && flush()) return 0;
            } else if (key == SDLK_F11) {
                full = !full;
                SDL_SetWindowFullscreen(window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            } else if (key == SDLK_F10) mute = !mute;
            else if (key == SDLK_EQUALS || key == SDLK_MINUS) {
                volume = std::clamp(volume + (key == SDLK_EQUALS ? 10 : -10), 0, 100);
                mute = false;
            } else if (key == SDLK_SPACE) one.state.paused = !one.state.paused;
            else if (key == SDLK_PERIOD && one.state.paused && !menu) advance = true;
            else if (key == SDLK_F3 && count == 2 && !menu) {
                bool connect = !one.memory.linkPeer;
                one.memory.linkPeer = connect ? &two.memory : nullptr;
                two.memory.linkPeer = connect ? &one.memory : nullptr;
            } else if (key == SDLK_F6 || key == SDLK_F7) {
                menu = key == SDLK_F6 ? 1 : 2;
                target = count == 1 ? 0 : -1;
            } else if (menu && target < 0) {
                if (key == SDLK_1 || key == SDLK_2) target = key - SDLK_1;
            } else if (menu && key >= SDLK_0 && key <= SDLK_9) {
                auto& player = players[target];
                int index = key == SDLK_0 ? 9 : key - SDLK_1;
                const auto& slot = player.slots[index];
                std::error_code error;
                bool used = std::filesystem::exists(slot, error);
                if (menu == 1 && used && !confirm(window, "Replace this save state?")) { menu = 0; continue; }
                if (menu == 2 && used && one.memory.linkPeer &&
                    !confirm(window, "Loading disconnects the cable. Finish any trades first. Continue?")) { menu = 0; continue; }
                bool paused = one.state.paused;
                bool ok = menu == 1 ? saveState(slot, player.cpu, player.state) :
                    used && flush() && loadState(slot, player.cpu, player.state, count == 2);
                if (ok && menu == 2) redraw = true;
                if (ok && menu == 2 && count == 2) {
                    one.memory.linkPeer = two.memory.linkPeer = nullptr;
                    one.state.paused = paused;
                }
                status = ok ? std::string(menu == 1 ? " - Saved " : " - Loaded ") + std::to_string(index+1) : " - Slot unavailable";
                menu = 0;
            }
        }
        int speed = SDL_GetKeyboardFocus() == window && !one.state.paused ? control.speed() : 1;
        std::string caption = title;
        if (count == 2 && !one.memory.linkPeer) caption += " - F3 reconnect";
        if (menu == 3) {
            caption += " - F5: " + std::to_string(control.target) + "x [2/3/4] T: " +
                (control.toggle ? "Toggle" : "Hold") + "   Enter: Done";
        } else if (menu) {
            caption += menu == 1 ? " - Save" : " - Load";
            caption += target < 0 ? " player [1/2]" : " slot [1-9, 0 for 10]";
        } else caption += one.state.paused ? " - Paused (. step)" : speed > 1 ? " - Fast "+std::to_string(speed)+"x" : status;
        if (mute) caption += " - Muted";
        if (caption != SDL_GetWindowTitle(window)) SDL_SetWindowTitle(window, caption.c_str());
        if (menu || (one.state.paused && !advance && !redraw)) { SDL_Delay(10); continue; }
        if ((audio && SDL_GetQueuedAudioSize(audio) >= 12000) || SDL_GetPerformanceCounter() < next) {
            SDL_Delay(1);
            continue;
        }
        advance = false;
        next = std::max(next + interval / speed, SDL_GetPerformanceCounter());
        for (int i = 0; i < count; i++) players[i].input(count==2 && !i ? 2 : i, SDL_GetKeyboardFocus() == window);
        if (!redraw) {
            if (count == 1) runGameFrame(one.cpu, one.state.frame);
            else runLinkedFrame(one.cpu, one.state.frame, two.cpu, two.state.frame);
        }
        auto now = SDL_GetPerformanceCounter();
        bool draw = speed == 1 || redraw || now >= nextDraw;
        redraw = false;
        if (draw) {
            nextDraw = speed > 1 ? std::max(nextDraw + interval, now) : now;
            SDL_RenderClear(renderer);
        }
        for (int i = 0; i < count; i++) {
            auto& p = players[i];
            if (p.cpu.isLocked()) {
                one.state.paused = true;
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CPU stopped", "Invalid instruction.", window);
            }
            if (!draw) continue;
            SDL_Rect area{i * 164, 0, 160, 144};
            if (SDL_UpdateTexture(p.texture, nullptr, p.memory.graphics().framebuffer().data(), 640) ||
                SDL_RenderCopy(renderer, p.texture, nullptr, &area)) {
                flush();
                return 1;
            }
        }
        if (draw) SDL_RenderPresent(renderer);
        if (audio && !mute && !one.state.paused) {
            const auto& left = one.memory.audio().buffer();
            const auto& right = two.memory.audio().buffer();
            output.resize(std::max(left.size(), right.size()));
            for (size_t i = 0; i < output.size(); i++) {
                int value = (i < left.size() ? left[i] : 0) + (i < right.size() ? right[i] : 0);
                output[i] = static_cast<int16_t>(value * volume / (100 * count));
            }
            double measured = rate.measure(speed);
            const auto& processed = tempo.process(output,SDL_GetQueuedAudioSize(audio)>=5120 ? speed : measured);
            if (!processed.empty() && SDL_QueueAudio(audio, processed.data(), static_cast<Uint32>(processed.size() * 2))) {
                audio = 0;
            }
        }
        for (auto& p : players) p.memory.audio().consume();
        if (++frames % 300 == 0 && !flush()) one.state.paused = true;
    }
}

int main(int argc, char** argv) {
    int count = argc - 1;
    if (count < 1 || count > 2) {
        std::cerr << "Usage: GameBoyPortable game.gb [second.gb]\n";
        return 2;
    }
    if (!initializeStorage()) {
        std::cerr << "Could not initialize the save folder.\n";
        return 1;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) return 1;
    auto window = SDL_CreateWindow("Game Boy Emulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   count * 640, 576, SDL_WINDOW_RESIZABLE);
    auto renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE) : nullptr;
    SDL_AudioSpec format{};
    format.freq = 48000;
    format.format = AUDIO_S16SYS;
    format.channels = 2;
    format.samples = 512;
    SDL_AudioDeviceID audio = 0;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) audio = SDL_OpenAudioDevice(nullptr, 0, &format, nullptr, 0);
    int result = 1;
    try {
        if (!renderer) throw std::runtime_error(SDL_GetError());
        result = play(window, renderer, audio, count, argv + 1);
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
    }
    if (audio) SDL_CloseAudioDevice(audio);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
