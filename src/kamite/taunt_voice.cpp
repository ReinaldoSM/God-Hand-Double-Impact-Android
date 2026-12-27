#include "kamite/skins.h"
#include "kamite/audio/spu2.h"
// The taunts' voice lines through the port (see taunt_voice.h).
#include "kamite/taunt_voice.h"
#include "kamite/disc_files.h"
#include "kamite/function_hooks.h"
#include "kamite/game_layout.h"
#include "kamite/log.h"
#include "kamite/olivia_voice.h"
#include "kamite/ses_bank.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ee_scheduler.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

namespace kamite::taunt_voice
{
    namespace
    {
        constexpr uint32_t kSeCall = 0x002CBA48u;     // cSnd_SeCall(snd, bank, id, obj, part, t1..t3): the handle, 0 = refused
        constexpr uint32_t kSoundManager = 0x005FEE00u;
        constexpr uint32_t kMoveMotion = 0x00157C18u; // moveMotion(obj): every object, every frame
        constexpr uint32_t kPack = 0x304u, kMotion = 0x428u, kClock = 0x430u;
        constexpr uint32_t kThreatening = 139u, kLoser = 551u;
        constexpr int kThreatId = 230, kLoserId = 218, kFirstVoiceId = 200; // bank 3 record = id - 200
        // the Gene record whose voice carries each of her taunts (volume, envelope, placement): Threat, Loser, her third
        // (no line of his: Threatening's, K Dec 14)
        constexpr uint32_t kTauntCarrier[3] = {kThreatId, kLoserId, kThreatId};
        // Gene's taunt lines' records: Threatening's three takes and Loser's one.
        constexpr int kGeneIds[] = {218, 230, 231, 232};

        uint32_t rd32(const uint8_t *rdram, uint32_t a)
        {
            uint32_t v;
            std::memcpy(&v, rdram + (a & (PS2_RAM_MASK & ~3u)), 4);
            return v;
        }
        bool inRam(uint32_t a, uint32_t size)
        {
            a &= PS2_RAM_MASK;
            return a >= 0x100000u && size <= PS2_RDRAM_SIZE - a;
        }
        uint32_t playerObj(const uint8_t *rdram) { return rd32(rdram, game::GameWork::address(game::GameWork::kPlayerObj)); }
        // Entry i of the player's motion pack (+0x304: u32 count, u32 offsets); 0 if it isn't there.
        uint32_t packEntry(const uint8_t *rdram, uint32_t pack, uint32_t i)
        {
            if (i == 0u || !inRam(pack, 8u) || i >= rd32(rdram, pack) || !inRam(pack + 4u + 4u * i, 4u))
                return 0u;
            const uint32_t o = rd32(rdram, pack + 4u + 4u * i);
            return o ? pack + o : 0u;
        }

        float g_geneLevel = 0.0f;
        // Every live record of Gene's voice (ids 200-267): its loudness (active RMS; a random group's: its takes' mean,
        // under its first id) and the first id of its group (record +0x21: id plays as id + irand % (n + 1)).
        std::map<int, float> g_voiceLevel;
        std::map<int, int> g_voiceBase;
        Her g_her;
        GuestFunction g_seCallInner = nullptr;
        bool g_portCall = false; // the port's own call at her taunt's start (herTauntStart): straight through

        // cSnd_SeCall from the port (the EE thread, inside the player's update): the handle, 0 = refused
        uint32_t seCall(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, uint32_t id, uint32_t obj)
        {
            if (!runtime || !runtime->hasFunction(kSeCall))
                return 0u;
            PS2Runtime::RecompiledFunction fn = runtime->lookupFunction(kSeCall);
            if (!fn)
                return 0u;
            const R5900Context saved = *ctx;
            const uint32_t args[8] = {kSoundManager, 0u, id, obj, 0u, 0u, 0u, 0u};
            for (int i = 0; i < 8; ++i)
                SET_GPR_U32(ctx, 4 + i, args[i]);
            ctx->pc = kSeCall; // a hooked function finds its hook by the pc
            g_portCall = true;
            runtime->eeScheduler().beginHostCall();
            fn(rdram, ctx, runtime);
            runtime->eeScheduler().endHostCall();
            g_portCall = false;
            const uint32_t handle = GPR_U32(ctx, 2);
            *ctx = saved;
            return handle;
        }

        // Olivia's taunt in play: its motion and clock, and whether her line started with it.
        struct HerPlay
        {
            uint32_t motion = 0u;
            float clock = 0.0f;
            bool line = false;
        } g_herPlay;

        // Double Impact: map only player voice calls, never enemy or impact banks.
        using Pcm=std::shared_ptr<const std::vector<int16_t>>;
        std::map<int,Pcm> actorLines[7];
        void loadActors(){
            const char* banks[]={"se/em50.ses","se/em52.ses","se/em54.ses","se/em00.ses","se/em02.ses","se/em03.ses","se/em56.ses"};
            // Gene voice only. Skip impacts, footsteps and other effects.
            constexpr int cues[][4]={
              {200,6,8,7},{201,7,7,6},{202,3,5,4},{203,5,6,5},{204,4,5,4},{205,5,6,5},
              {206,1,1,1},{207,0,0,0},{208,2,4,2},{209,1,2,1},{210,11,11,14},{211,10,10,11},
              {214,9,9,9},{215,0,0,0},{216,2,1,1},{217,1,2,2},{218,11,14,10},
              {220,10,10,11},{221,11,11,14},{222,10,10,11},{223,11,11,14},
              {225,6,4,3},{226,4,5,4},{227,5,6,5},{228,7,7,7},
              {230,10,16,10},{231,10,16,14},{232,14,10,11},{238,4,5,4},{239,5,6,5},{243,10,10,11}};
            for(int who=0;who<7;++who){
                std::vector<uint8_t> bank;
                auto src=disc_files::find(banks[who]);
                if(!src || !disc_files::read(*src,bank))continue;
                std::map<int,Pcm> cache;
                for(auto &cue:cues){
                        int take=who<3?cue[who+1]:cue[1];
                        if(who==6){
                            // em56: hurt, exertion, power and taunts. Never sample the effect tail.
                            switch(cue[0]){
                              case 200:case 201:case 228:take=4;break;
                              case 202:case 203:case 204:case 205:take=5;break;
                              case 206:case 207:case 209:take=0;break;
                              case 208:case 216:case 225:take=2;break;
                              case 210:case 211:case 217:case 220:case 221:take=6;break;
                              case 214:case 215:take=8;break;
                              case 218:case 238:take=11;break;
                              case 230:take=14;break;
                              case 231:take=15;break;
                              case 232:take=10;break;
                              case 243:take=21;break;
                              default:take=7;break;
                            }
                        }else if(who>=3){
                            switch(cue[0]){
                              case 200:case 201:case 228: take=6;break;
                              case 202:case 204:case 226:case 238:take=4;break;
                              case 203:case 205:case 227:case 239:take=5;break;
                              case 206:case 209:case 217:take=1;break;
                              case 207:case 215:take=0;break;
                              case 208:case 216:case 225:take=2;break;
                              case 214:take=9;break;
                              case 218:take=16;break;
                              case 230:case 231:case 232:take=who==4?11:10;break;
                              default:take=who==4?10:11;break;
                            }
                        }

                    if(!cache.count(take)){
                        ses_bank::Sound snd;
                        if(!ses_bank::decode(bank,take,snd)||snd.pcm.empty()||snd.rate<4000)continue;
                        auto pcm=std::make_shared<std::vector<int16_t>>(snd.pcm.size()*48000ull/snd.rate);
                        for(size_t i=0;i<pcm->size();i++){
                            auto pos=i*uint64_t(snd.rate);
                            auto k=pos/48000;
                            float f=float(pos%48000)/48000.f;
                            auto a=snd.pcm[k],b=k+1<snd.pcm.size()?snd.pcm[k+1]:a;
                            (*pcm)[i]=int16_t((a+(b-a)*f)*.57f*snd.volume);
                        }
                        cache[take]=pcm;
                    }
                    actorLines[who][cue[0]]=cache[take];
                }
                KM_INFO(Boot,"Voice bank "<<banks[who]<<" lines="<<actorLines[who].size());
            }
        }
        void duoLine(uint32_t handle,int id,int side,int skin){
            if(!handle||skin<4||skin>11)return;
            auto it=g_voiceBase.find(id);
            int base=it==g_voiceBase.end()?id:it->second;
            if(skin==4){
                if((id==218||(id>=230&&id<=232)) &&
                    olivia_voice::bindTaunt(handle,id==218?olivia_voice::Loser:olivia_voice::Threat,olivia_voice::Normal,side))return;
                if(!olivia_voice::hasVoice(base))base=id<210?200:210;
                olivia_voice::bindVoice(handle,base,voiceLevel(base),side);
                return;
            }
            auto &bank=actorLines[skin-5];
            for(int key:{id,base,id<210?200:210}){
                auto line=bank.find(key);
                if(line==bank.end())continue;
                audio::bindPortLine(handle,{line->second,0x44000000u|unsigned(skin<<8)|unsigned(key),uint8_t(5+side)});
                break;
            }
        }
        void seCallWrapped(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t id = GPR_U32(ctx, 6), obj = GPR_U32(ctx, 7), ra = GPR_U32(ctx, 31);
            if(duoskin::packsReady){
                int side=obj && obj==duoskin::actors[0]?0:obj && obj==duoskin::actors[1]?1:-1;
                int skin=side>=0?duoskin::pick[side].load():0;
                bool voiced=skin>=4 && id>=200 && id<=267 && GPR_U32(ctx,5)==0 &&
                    inRam(obj,kPack+4) && duoskin::addr[side][0] && rd32(rdram,obj+kPack)==duoskin::addr[side][0];
                g_seCallInner(rdram,ctx,runtime);
                if(voiced)duoLine(GPR_U32(ctx,2),int(id),side,skin);
                return;
            }
            if (g_portCall || !g_her.state || obj == 0u || obj != playerObj(rdram) || id < 200u || id > 267u || !inRam(obj, kClock + 4u))
            {
                g_seCallInner(rdram, ctx, runtime);
                return;
            }
            // Playing as Olivia. A taunt's line of Gene's: refused while hers plays (she started it on the taunt's first
            // frame, herTauntStart); without one of hers, his plays as the game's.
            const uint32_t pack = rd32(rdram, obj + kPack), motion = rd32(rdram, obj + kMotion);
            if ((id >= static_cast<uint32_t>(kThreatId) && id <= static_cast<uint32_t>(kThreatId) + 2u) || id == static_cast<uint32_t>(kLoserId))
            {
                const bool taunt = motion != 0u && (id == static_cast<uint32_t>(kLoserId) ? motion == packEntry(rdram, pack, kLoser)
                                                                                           : motion == packEntry(rdram, pack, kThreatening));
                if (taunt)
                {
                    if (g_herPlay.line && g_herPlay.motion == motion)
                    {
                        SET_GPR_U32(ctx, 2, 0u);
                        ctx->pc = ra;
                        return;
                    }
                    g_seCallInner(rdram, ctx, runtime);
                    return;
                }
            }
            // The rest of Gene's voice (K's Sounds mapping): the game's call goes ahead, hers rides its voice.
            auto base = g_voiceBase.find(static_cast<int>(id));
            const int first = base != g_voiceBase.end() ? base->second : static_cast<int>(id);
            g_seCallInner(rdram, ctx, runtime);
            const uint32_t handle = GPR_U32(ctx, 2);
            if (handle != 0u && olivia_voice::hasVoice(first))
                olivia_voice::bindVoice(handle, first, voiceLevel(first));
        }

        // moveMotion's entry, playing as Olivia: her line starts on a taunt's first frame (K: right after the press).
        struct Gesture { uint32_t pack=0; bool alternate=false; int visible=-1; } gestures[2];
        void gestureStart(uint8_t* r,R5900Context* ctx,PS2Runtime*){
            auto actor=GPR_U32(ctx,4);
            int side=actor==duoskin::actors[0]?0:actor==duoskin::actors[1]?1:-1;
            if(!actor || side<0 || (duoskin::pick[side]!=6 && duoskin::pick[side]!=11) || !inRam(actor,kPack+4))return;
            auto pack=rd32(r,actor+kPack);
            if(!pack || pack!=duoskin::addr[side][0] || !inRam(pack,2490) || rd32(r,pack)!=621)return;
            auto requested=GPR_U32(ctx,5);
            if(!requested || (requested!=packEntry(r,pack,139) && requested!=packEntry(r,pack,551)))return;
            auto& st=gestures[side];
            if(st.pack!=pack)st={pack,false,-1};
            unsigned i=st.alternate?619:139;
            auto m=packEntry(r,pack,i),q=packEntry(r,pack,i+1);
            if(!m || !q || !inRam(m,8) || !inRam(q,36))return;
            SET_GPR_U32(ctx,5,m);
            SET_GPR_U32(ctx,6,q);
            st.alternate=!st.alternate;
        }
        void staffUpdate(uint8_t* r,R5900Context* ctx,PS2Runtime*){
            auto actor=GPR_U32(ctx,4);
            int side=actor==duoskin::actors[0]?0:actor==duoskin::actors[1]?1:-1;
            if(!actor || side<0 || duoskin::pick[side]!=6 || !inRam(actor,kMotion+4))return;
            auto pack=rd32(r,actor+kPack);
            if(!pack || pack!=duoskin::addr[side][0] || !inRam(pack,2490) || rd32(r,pack)!=621)return;
            auto& st=gestures[side];
            auto mot=rd32(r,actor+kMotion);
            unsigned slot=mot && mot==packEntry(r,pack,139)?139:mot && mot==packEntry(r,pack,619)?619:0;
            bool show=slot!=0;
            auto node=rd32(r,actor+0x25c);
            for(int j=0;j<40 && inRam(node,0x418);j++,node=rd32(r,node+0x404)){
                auto info=rd32(r,node+0x414);
                if(!inRam(info,16) || std::memcmp(r+((info+8)&PS2_RAM_MASK),"s_wand",6))continue;
                auto flags=rd32(r,node+0x380);
                flags=show?(flags&~1u):(flags|1u);
                std::memcpy(r+((node+0x380)&PS2_RAM_MASK),&flags,4);
                if(st.visible!=int(show) && std::getenv("GHR_DUO_TEST"))
                    KM_INFO(Game,"Shannon wand P"<<side+1<<" visible="<<show<<" slot="<<slot);
                st.visible=int(show);
                break;
            }
        }
        void herTauntStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t obj = GPR_U32(ctx, 4);
            if (obj == 0u || obj != playerObj(rdram) || !inRam(obj, kClock + 4u))
                return;
            const uint32_t pack = rd32(rdram, obj + kPack), motion = rd32(rdram, obj + kMotion);
            const int taunt = motion == 0u ? -1
                              : motion == packEntry(rdram, pack, kThreatening)              ? olivia_voice::Threat
                              : motion == packEntry(rdram, pack, kLoser)                    ? olivia_voice::Loser
                              : g_her.taunt3 && motion == packEntry(rdram, pack, g_her.taunt3) ? olivia_voice::Crazy
                                                                                               : -1;
            if (taunt < 0)
            {
                g_herPlay = {};
                return;
            }
            float clock;
            std::memcpy(&clock, rdram + ((obj + kClock) & PS2_RAM_MASK), 4);
            if (g_herPlay.motion != motion || clock < g_herPlay.clock)
            {
                // a new play of it: her line on a voice of the game's own call for the taunt's id, made now (K: right
                // after the press); with a line of hers, Gene's call later in the taunt is refused even if this one was
                const int state = g_her.state(rdram, obj);
                const bool line = olivia_voice::hasTaunt(taunt, state);
                if (line)
                    if (const uint32_t handle = seCall(rdram, ctx, runtime, kTauntCarrier[taunt], obj))
                        olivia_voice::bindTaunt(handle, taunt, state);
                g_herPlay = {motion, clock, line};
            }
            else
                g_herPlay.clock = clock;
        }
    }

    float activeRms(const float *x, size_t n, int rate)
    {
        const size_t w = std::max<size_t>(1u, static_cast<size_t>(rate) / 50u), windows = n / w;
        std::vector<float> rms(windows);
        float loudest = 0.0f;
        for (size_t i = 0; i < windows; ++i)
        {
            double s = 0.0;
            for (size_t j = 0; j < w; ++j)
                s += static_cast<double>(x[i * w + j]) * x[i * w + j];
            rms[i] = static_cast<float>(std::sqrt(s / static_cast<double>(w)));
            loudest = std::max(loudest, rms[i]);
        }
        double sum = 0.0;
        size_t count = 0u;
        for (const float r : rms)
            if (r > loudest * 0.1f)
                sum += static_cast<double>(r) * r, ++count;
        return count ? static_cast<float>(std::sqrt(sum / static_cast<double>(count))) : 0.0f;
    }

    float geneLevel() { return g_geneLevel; }

    float voiceLevel(int id)
    {
        auto it = g_voiceLevel.find(id);
        return it != g_voiceLevel.end() ? it->second : 0.0f;
    }

    void setHer(const Her &her) { g_her = her; }

    void install(PS2Runtime &)
    {
        if(duoskin::packsReady)loadActors();
        if (g_her.state == nullptr && !duoskin::packsReady)
            return; // Gene: the game's own voice, nothing to wrap
        olivia_voice::install();
        std::vector<uint8_t> ses;
        const auto file = disc_files::find("se/pl00.ses");
        if (!file || !disc_files::read(*file, ses))
            ses.clear();
        // Gene's whole voice's loudness, for her lines in its place: per id (a random group's: its takes' mean) and his
        // taunt takes' mean, for her taunt lines.
        double taunts = 0.0;
        int tauntTakes = 0;
        std::map<int, std::pair<double, int>> sum;
        for (int id = 200; id <= 267 && !ses.empty(); ++id)
        {
            ses_bank::Sound s;
            if (!ses_bank::decode(ses, id - kFirstVoiceId, s) || g_voiceBase.count(id))
                continue;
            for (int k = 0; k <= s.randomCount && id + k <= 267; ++k)
                g_voiceBase[id + k] = id;
            for (int k = 0; k <= s.randomCount && id + k <= 267; ++k)
            {
                ses_bank::Sound take;
                if (!ses_bank::decode(ses, id + k - kFirstVoiceId, take))
                    continue;
                std::vector<float> x(take.pcm.size());
                std::transform(take.pcm.begin(), take.pcm.end(), x.begin(), [](int16_t v) { return v / 32768.0f; });
                const float level = activeRms(x.data(), x.size(), take.rate);
                auto &acc = sum[id];
                acc.first += level;
                ++acc.second;
                if (std::find(std::begin(kGeneIds), std::end(kGeneIds), id + k) != std::end(kGeneIds))
                    taunts += level, ++tauntTakes;
            }
        }
        for (const auto &[id, acc] : sum)
            if (acc.second > 0)
                g_voiceLevel[id] = static_cast<float>(acc.first / acc.second);
        if (tauntTakes > 0)
            g_geneLevel = static_cast<float>(taunts / tauntTakes);
        const int voices = olivia_voice::loadVoices(), lines = olivia_voice::load();
        KM_INFO(Boot, "taunt voice: " << tauntTakes << " of " << std::size(kGeneIds) << " of Gene's taunt takes (level " << g_geneLevel << "), "
                                       << g_voiceLevel.size() << " voice ids measured from se/pl00.ses; Olivia: " << lines << " taunt lines, "
                                       << voices << " voice ids, on the game's voices");
        if (lines <= 0 && voices <= 0 && !duoskin::packsReady)
            return;
        if (!(g_seCallInner = FunctionHooks::instance().replaceBehindObservers(kSeCall, "cSnd_SeCall (Olivia's voice on the game's)",
                                                                              &seCallWrapped, ReplacementStatus::Native,
                                                                              "Olivia's lines bound to the game's voice calls")))
        {
            KM_WARN(Boot, "taunt voice: cSnd_SeCall could not be wrapped: Gene's voice stays");
            return;
        }
        if (lines > 0 && g_her.state)
            FunctionHooks::instance().observeEntry(kMoveMotion, "taunt_voice_her", &herTauntStart);
        if(duoskin::packsReady){
            FunctionHooks::instance().observeEntry(0x002A8578u,"duo_gesture_start",&gestureStart);
            FunctionHooks::instance().observeEntry(kMoveMotion,"shannon_gesture",&staffUpdate);
            FunctionHooks::instance().observeEntry(0x14B6F8u,"shannon_prop",&staffUpdate);
        }
        olivia_voice::preload();
    }
}
