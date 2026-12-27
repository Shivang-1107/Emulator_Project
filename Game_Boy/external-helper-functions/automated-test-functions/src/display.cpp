#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "emulator/emulator.h"
#include <iostream>
#include <memory>

struct Session {
    Memory memory{std::vector<uint8_t>{}};
    CPU cpu{memory};
    unsigned carry=0;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
};

static bool exercise(int count, char** games) {
    auto window=std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Display check",0,0,160*count,144,SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    auto renderer=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>(
        window ? SDL_CreateRenderer(window.get(),-1,SDL_RENDERER_SOFTWARE) : nullptr,SDL_DestroyRenderer);
    if (!renderer) return false;
    SDL_AudioSpec spec{};
    spec.freq=48000;
    spec.format=AUDIO_S16SYS;
    spec.channels=2;
    spec.samples=512;
    auto audio=SDL_OpenAudioDevice(nullptr,0,&spec,nullptr,0);
    if (!audio) return false;
    Session players[2];
    for (int i=0;i<count;++i) {
        auto& p=players[i];
        startGame(std::filesystem::u8path(games[i]),p.cpu,p.memory,builtInBoot(),false);
        p.texture.reset(SDL_CreateTexture(renderer.get(),SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STREAMING,160,144));
        if (!p.texture) return false;
        if (count==2) p.memory.linkPeer=&players[1-i].memory;
    }
    auto& a=players[0];
    auto& b=players[1];
    for (int n=0;n<12;++n) {
        if (count==2) runLinkedFrame(a.cpu,a.carry,b.cpu,b.carry);
        else runGameFrame(a.cpu,a.carry);
        for (int i=0;i<count;++i) {
            auto& p=players[i];
            SDL_Rect rect{i*160,0,160,144};
            if (p.cpu.isLocked() || SDL_UpdateTexture(p.texture.get(),nullptr,p.memory.graphics().framebuffer().data(),640)
                || SDL_RenderCopy(renderer.get(),p.texture.get(),nullptr,&rect)) return false;
            auto& sound=p.memory.audio();
            if (SDL_QueueAudio(audio,sound.buffer().data(),static_cast<Uint32>(sound.buffer().size()*2))) return false;
            sound.consume();
        }
        SDL_RenderPresent(renderer.get());
    }
    bool ok=SDL_GetQueuedAudioSize(audio)>0 && !a.memory.booting() && (count==1 || !b.memory.booting());
    SDL_CloseAudioDevice(audio);
    return ok;
}

int main(int argc,char** argv) {
    SDL_SetMainReady();
    if (argc<2 || argc>3 || SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)) return 1;
    bool ok=exercise(argc-1,argv+1);
    if (!ok) std::cerr<<SDL_GetError()<<'\n';
    SDL_Quit();
    return ok ? 0 : 1;
}
