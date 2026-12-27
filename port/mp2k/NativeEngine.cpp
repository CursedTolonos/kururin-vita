#include "MP2KContext.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

// The executable owns the player. All sequences, instrument banks and samples
// are resolved through the immutable cartridge buffer, before game relocation.
extern "C" unsigned char gMPlayInfo_SE2[];
namespace {
std::vector<uint8_t> cartridge;
std::unique_ptr<Rom> image;
std::unique_ptr<MP2KContext> engine;
constexpr size_t playerTable = 0x21058, songTable = 0x21088;
struct Fade { unsigned step = 0, left = 0, volume = 64; };
std::array<Fade,4> fades;
bool enabled;

unsigned playerId(const void* p) { return p == gMPlayInfo_SE2 ? 2 : 0; }
}
extern "C" {
unsigned nativeMaxChannels;
void NativeAudioLoadCartridge(const uint8_t* data, size_t size) {
    engine.reset();
    image.reset();
    cartridge.assign(data, data + size);
    image = std::make_unique<Rom>(Rom::LoadFromBufferRef(cartridge));
}
void m4aSoundInit() {
    if (!image) return;
    PlayerTableInfo players;
    for (unsigned i=0;i<4;i++) {
        const size_t p=playerTable + 12*i;
        players.push_back({image->ReadU8(p+8),image->ReadU8(p+10)});
    }
    SongTableInfo songs;
    songs.pos=songTable;
    songs.count=0;
    for (size_t p=songTable;p+8<=cartridge.size();p+=8) {
        uint32_t ptr=image->ReadU32(p);
        if (ptr<0x08000000 || ptr-0x08000000>=cartridge.size() || image->ReadU16(p+4)>=4) break;
        ++songs.count;
    }
    MP2KSoundMode mode;
    mode.vol=15; mode.freq=4; mode.maxChannels=8; mode.dacConfig=8;
    AgbplaySoundMode output;
    output.resamplerTypeNormal=ResamplerType::LINEAR;
    output.resamplerTypeFixed=ResamplerType::LINEAR;
    engine=std::make_unique<MP2KContext>(53520,-1,*image,mode,output,songs,players);
    fades={}; enabled=true;
}
void m4aSoundVSync() {}
void m4aSoundVSyncOff() { enabled=false; }
void m4aSoundVSyncOn() { enabled=true; }
void m4aSoundMain() {}
void m4aSoundMode(uint32_t mode) { if ((mode>>8)&15) nativeMaxChannels=(mode>>8)&15; if(engine) engine->m4aSoundMode(mode); }
void m4aSongNumStart(uint16_t s) { if(engine && s<engine->songTableInfo.count) { fades[engine->m4aSongNumPlayerGet(s)]={};engine->m4aSongNumStart(s); } }
void m4aSongNumStartOrChange(uint16_t s) {
    if (!engine || s >= engine->songTableInfo.count) return;
    unsigned id = engine->m4aSongNumPlayerGet(s);
    auto &player = engine->players[id];
    if (!player.playing || player.finished || player.songHeaderPos != image->ReadAgbPtrToPos(songTable + 8*s))
        fades[id] = {};
    engine->m4aSongNumStartOrChange(s);
}
void m4aSongNumStartOrContinue(uint16_t s) {
    if (!engine || s >= engine->songTableInfo.count) return;
    unsigned id = engine->m4aSongNumPlayerGet(s);
    if (!engine->players[id].playing || engine->players[id].songHeaderPos != image->ReadAgbPtrToPos(songTable + 8*s))
        fades[id] = {};
    engine->m4aSongNumStartOrContinue(s);
}
void m4aMPlayStop(void* p) { if(engine) engine->m4aMPlayStop(playerId(p)); }
void m4aMPlayAllStop() { if(engine) engine->m4aMPlayAllStop(); }
void m4aMPlayFadeOut(void* p,uint16_t speed) { fades[playerId(p)]={std::max(1u,unsigned(speed)),1,64}; }
int NativePlayerActive(void* p) { if(!engine) return 0; auto &v=engine->players[playerId(p)];return v.playing && !v.finished; }
float NativePlayerVolume(unsigned player){return fades.at(player).volume/64.0f;}
void NativeAudioRender(int16_t (*out)[2], unsigned frames) {
    for (unsigned i = 0; i < frames; ++i) out[i][0] = out[i][1] = 0;
    if(!engine || !enabled) return;
    for(unsigned i=0;i<fades.size();++i) {
        Fade &f=fades[i];
        if(f.step && !--f.left) {
            f.left=f.step; f.volume-=4;
            if(!f.volume){engine->m4aMPlayStop(i);f.step=0;}
        }
    }
    unsigned at=0;
    for(unsigned part=0;part<4;++part) {
        engine->m4aSoundMain();
        for(const auto &s:engine->masterAudioBuffer){
            if(at>=frames) break;
            out[at][0]=int16_t(std::clamp(s.left * 0.8f,-1.f,1.f)*32767);
            out[at++][1]=int16_t(std::clamp(s.right * 0.8f,-1.f,1.f)*32767);
        }
    }
}
}
