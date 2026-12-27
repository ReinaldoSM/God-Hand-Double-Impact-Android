// God Hand: Double Impact | Morebs | 2026-12-17 | Added in this modified distribution | GPL-3.0
#include <cstdlib>
#pragma once
#include <cstdint>
#include <atomic>
namespace ghview {
    // The church uses the same actor model in both phases. emNo changes on transformation.
    constexpr bool demonElvis(unsigned room,unsigned emNo){
        return room==0x504 && emNo==0x260;
    }
    inline thread_local uint32_t heldVictim=0;
    struct Arrival {unsigned actor=0,tick=0;bool active=false;};
    inline Arrival arrival{};
    // Scenario, event, subscreen, room jump, event2, door jump, movie, soft event.
    inline bool script(uint32_t flags){return (flags&0x6a08a040u)!=0;}
    struct Impact {float x,y,z;unsigned age;bool heavy;};
    inline void (*chooseLane)(const uint8_t*,float,float,float,float&,float&)=nullptr;
    inline float formationX=0,formationZ=0,flight=0;
    inline uint32_t jointTarget=0,inviteMask=0;
    inline uint32_t wheelTarget[2]{};
    inline bool cannonGame=false;
    inline std::atomic<unsigned> startPress{0};
    inline void (*clearSplit)()=nullptr;
    inline bool escaping[2]{};
    inline bool paused[2]{};
    struct TechniqueView { bool on=false; float target[3]{},eye[3]{},fov=0; };
    inline TechniqueView techniques[2]{};
    inline uint32_t hiddenLayers=0;
    inline Impact strikes[2]{};
    inline bool finishing(unsigned state){return !(state&255u) && (state&65535)>=0x3800 && (state&65535)<=0x4300;}
    using FlashFn=void(*)(unsigned,unsigned,float,float,float);
    inline FlashFn flash=nullptr;
    inline void (*endBar)(uint8_t*)=nullptr;
    inline uint32_t partner=0,side=0,next=0;
    inline bool enabled(){static const bool active=std::getenv("GHR_SPLIT") && std::getenv("GHR_SPLIT")[0]=='1';return active;}
}
