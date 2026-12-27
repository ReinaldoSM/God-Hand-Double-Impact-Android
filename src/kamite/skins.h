// God Hand: Double Impact | Morebs | 2026-12-17 | Added in this modified distribution | GPL-3.0
#pragma once
#include <array>
#include <cstdlib>
#include <string>
#include <atomic>
#include <vector>
#include <fstream>
#include <cstdio>
#include <cstdint>
namespace duoskin {
inline std::vector<uint8_t> packs[5][2],custom[2][2];
inline std::atomic<int> pick[2]{0,0};
inline uint32_t pending=0, actors[2]{}, addr[2][2]{};
}

#include <chrono>
#include <mutex>
namespace duoskin {
inline std::mutex lock;
inline std::atomic<bool> title{};
inline std::atomic<long long> last{};
inline long long now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline std::atomic<bool> overlayReady{},packsReady{};
inline bool available(){return title && overlayReady && packsReady && now()-last<2000;}
inline std::string selectionFile(){
    auto home=std::getenv("KAMITE_HOME");
    return std::string(home?home:".")+"/coop-skins.ini";
}
inline std::vector<uint8_t> extra[6],azelBody,azelCoat;
inline std::atomic<unsigned> pauseHint[2]{};
inline std::atomic<int> roster{2};
inline bool open=false,release=false,ready[2]{};
inline unsigned prev[2]{};
inline int choice[2]{},outfit[2]{},street[2]{8,8};
inline void savePicks(){
    std::ofstream out(selectionFile());
    out<<pick[0].load()<<' '<<pick[1].load()<<' ';
    out.flush();
    if(!out)std::fprintf(stderr,"Failed to save coop-skins.ini\n");
}
inline void beginSelectionLocked(){
    open=true;
    for(int i=0;i<2;i++){choice[i]=pick[i];street[i]=choice[i]>=8 && choice[i]<=10?choice[i]:8;outfit[i]=choice[i]>=4?0:choice[i];ready[i]=false;}
}
template<class Pad> bool poll(Pad &a,Pad &b){
    std::lock_guard guard(lock);
    unsigned edge[2]{};
    for(int i=0;i<2;++i){
        auto &p=i?b:a;
        unsigned k=p.connected?p.buttons:0;
        if(open && p.connected){
            if(p.leftX<50)k|=128;
            if(p.leftX>206)k|=32;
            if(p.leftY<50)k|=16;
            if(p.leftY>206)k|=64;
        }
        edge[i]=k&~prev[i];prev[i]=k;
    }
    unsigned both=edge[0]|edge[1];
    if(!available()){open=false;release=false;return false;}
    static bool first=true;
    if(!open && !release && (first || (both&0x1000))){
        first=false;
        beginSelectionLocked();
        edge[0]=edge[1]=both=0;
    }
    if(release){release=prev[0]||prev[1];}
    else if(!open)return false;
    else if(both&0x2000){
        open=false;release=true;
    }else if(both&8){
        for(int i=0;i<2;i++)pick[i]=choice[i];
        savePicks();
        open=false;release=true;
    }else for(int i=0;i<2;i++){
        auto k=edge[i];
        if(k&0xca0){int count=roster.load();
            int next=((choice[i]<4?0:choice[i]==11?6:choice[i]>=8?5:choice[i]-3)+((k&0x480)?count-1:1))%count;
            choice[i]=next==6?11:next==5?street[i]:next?next+3:outfit[i];ready[i]=false;}
        if((k&80)&&choice[i]<4){choice[i]=outfit[i]=(choice[i]+((k&16)?3:1))%4;ready[i]=false;}
        if((k&80)&&choice[i]>=8&&choice[i]<=10){choice[i]=street[i]=8+(choice[i]-8+((k&16)?2:1))%3;ready[i]=false;}
        if(k&0x4000){
            pick[i]=choice[i];
            ready[i]=true;
            savePicks();
        }
    }
    bool x=a.connected,y=b.connected;a={};b={};a.connected=x;b.connected=y;return true;
}
}
