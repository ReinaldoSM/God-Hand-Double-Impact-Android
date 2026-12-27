// Morebs | 26/12/2026 | Double Hell | GPL-3.0
// Morebs 2026-12-25 | Double Impact co-op maintenance | GPL-3.0
// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
        // NTSC-U SLUS-21503. Keep the persistent player pointer and save HP owned by P1.
        // The actor factory registers a new object; pl00::Initialize builds its skeleton,
        // coat and collision units. Never copy a live actor or reuse its pose pointers.
        constexpr uint32_t geneTick=0x108ab0, genePtr=0x747a94, padBase=0x7474a0;
        GuestFunction baseDress[2]{},attachCoat=nullptr;
        // The event module creates its own Gene, but calls GetJacket on the
        // gameplay slot. Keep the disc outfit's render data for that binding.
        // Preserve live task links, visibility, transforms and actor identity.
        struct SceneCoat {
            unsigned owner=0;
            bool movie=false;
            uint8_t other[0x20d8]{};
            void exchange(uint8_t*r){
                auto swapRange=[&](unsigned a,unsigned b){
                    for(unsigned i=a;i<b;i++)std::swap(r[owner+i],other[i]);
                };
                swapRange(0x144,0x148);
                swapRange(0x220,0x23c); // matching DMA packets for this mesh
                swapRange(0x25c,0x2ac);
                swapRange(0x2b1,0x2e4);
                swapRange(0x304,0x20a8);
                movie=!movie;
            }
        } sceneCoat;
        void bindCoat(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            unsigned a=GPR_U32(c,4),parent=GPR_U32(c,5);
            if(a && a==sceneCoat.owner && inRam(a,0x20d8) && rd32(r,a+0x214)==0x41b6a0 &&
               parent && inRam(parent,0x310)){
                unsigned vt=rd32(r,parent+0x214);
                bool event=vt==0x44b528;
                if((event || vt==0x41d220) && event!=sceneCoat.movie){
                    sceneCoat.exchange(r);
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Scene jacket event="<<event<<" parent="<<std::hex<<parent<<" pack="<<rd32(r,a+0x304)<<" via="<<GPR_U32(c,31));
                }
            }
            attachCoat(r,c,rt);
        }
        template<int coat> void dress(uint8_t *r,R5900Context *cpu,PS2Runtime *runtime){
            using namespace duoskin;
            auto p=GPR_U32(cpu,4);
            int slot=-1;
            if constexpr(coat){
                for(int i=0;i<2;i++)if(actors[i] && rd32(r,actors[i]+0x68c)==p)slot=i;
            }else if(inRam(p,0x1690)&&rd32(r,p+0x214)==0x41d220){
                slot=p==pending;
                if(slot)pending=0;
                actors[slot]=p;
            }
            // r806 grants dual arms through shared story state. Only the stock
            // Gene pair of meshes needs the native visual upgrade. For every
            // other selection keep the normal per-actor body and coat hooks.
            const auto storySave=rd32(r,0x569b70);
            const bool dualArms=rd16(r,0x747a50)==0x801 && storySave &&
                inRam(storySave,0xb0) && (r[storySave+0xae]&1);
            const bool nativeGene=slot>=0 && dualArms && r[storySave+0xae]==1 &&
                pick[slot]==0 && custom[slot][0].empty() && custom[slot][1].empty();
            if(slot>=0 && dualArms && std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Story arms P"<<slot+1<<" coat="<<coat<<" skin="<<pick[slot]<<" native="<<nativeGene);
            if constexpr(coat){
                if(slot==0){
                    sceneCoat={};
                    if(!nativeGene && (pick[0]!=0 || !custom[0][1].empty()) &&
                       inRam(p,0x20d8) && rd32(r,p+0x214)==0x41b6a0 && rd32(r,p+0x304)){
                        // Initialize once per room, before installing the selected pack.
                        // No extra actor, no allocation on subsequent cuts.
                        uint8_t initial[sizeof sceneCoat.other];
                        std::memcpy(initial,r+p,sizeof initial);
                        auto temp=*cpu;
                        runtime->eeScheduler().beginHostCall();
                        try{baseDress[1](r,&temp,runtime);}
                        catch(...){runtime->eeScheduler().endHostCall();throw;}
                        runtime->eeScheduler().endHostCall();
                        if(GPR_U32((&temp),2) && rd32(r,p+0x278) && rd32(r,p+0x25c)){
                            sceneCoat.owner=p;
                            std::memcpy(sceneCoat.other,r+p,sizeof initial);
                        }
                        if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Scene jacket prepared="<<std::hex<<sceneCoat.owner<<" dat="<<rd32(r,p+0x304)<<" mesh="<<rd32(r,p+0x25c));
                        std::memcpy(r+p,initial,sizeof initial);
                    }
                }
            }
            if(slot>=0 && !nativeGene){
                int skin=pick[slot];
                auto &data=custom[slot][coat].empty()?(skin==11?(coat?azelCoat:azelBody):skin>=5?(coat?packs[4][1]:extra[skin-5]):packs[skin][coat]):custom[slot][coat];
                auto &dst=addr[slot][coat];
                constexpr unsigned tag=0x534b4900;
                unsigned id=tag+slot*2+coat;
                if(dst && rd32(r,dst-12)!=id)dst=0;
                if(dst && kamite::xram_heap::blockRoom(r,dst)<data.size()){
                    kamite::xram_heap::free(r,dst);dst=0;
                }
                if(!data.empty()){
                    if(!dst)dst=kamite::xram_heap::alloc(r,static_cast<uint32_t>(data.size()),128,id);
                    if(dst){
                        auto original=rd32(r,p+0x304);
                        memcpy(r+dst,data.data(),data.size());
                        // 114120 resolves the activation MOT/SEQ at +10/+14.
                        // Both actors borrow only these records from the transformed
                        // story pack, never its mesh, meter or active state.
                        if(!coat && dualArms && original && original!=dst && inRam(original,0x18) && data.size()>=0x18){
                            auto mot=rd32(r,original+0x10),seq=rd32(r,original+0x14);
                            if(mot && seq && mot<0x400000 && seq<0x400000 && inRam(original+mot,16) && inRam(original+seq,16)){
                                wr32(r,dst+0x10,original+mot-dst);
                                wr32(r,dst+0x14,original+seq-dst);
                                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Dual activation P"<<slot+1<<" motion="<<original+mot<<" seq="<<original+seq<<" dat="<<original);
                            }
                        }
                        wr32(r,p+0x304,dst);
                    }
                }
                KM_INFO(Game,"Skin P"<<slot+1<<" pick="<<skin<<" coat="<<coat<<" actor="<<std::hex<<p<<" dat="<<rd32(r,p+0x304));
            }
            baseDress[coat](r,cpu,runtime);
            if constexpr(coat){
                // The second Initialize writes the global jacket after the first.
                // The scene director must always borrow from the story actor.
                if(slot==1 && actors[0] && inRam(actors[0],0x690) && rd32(r,actors[0]+0x214)==0x41d220)
                    wr32(r,0x747a98,rd32(r,actors[0]+0x68c));
            }
        }
        GuestFunction origGene=nullptr;
        struct Partner {
            uint32_t room=0,one=0,two=0,age=0,ticks=0,previous=0;
            bool tried=false;
            unsigned spawnRetries=0;
            void poolBusy(){
                if(spawnRetries<4)++spawnRetries;
                tried=false;age=0;
            }
            bool escort=false,casinoBattle=false,circusReturn=false;
            unsigned shopHp=0,shopOrbs=0,reelStart=0;
            float beforeEvent[3]{};
            uint32_t reelPress=0,keys[4]{},axis=0,raw=0x80808080;
            unsigned areaTick=0,areaPlayer=0,scenePlayer=0,waveSite=0;
            float waveX=0,waveZ=0;
            unsigned camSite=0,clip=0,clock=0,doorWait=0,guideOwner=0,guideAge=0,prompt=0,offered[19]{};
            std::map<uint32_t,bool> pickups;
            struct ManualTask {unsigned callback,argument,actor,room,readSerial;};
            std::map<unsigned,ManualTask> manual;
            // Morebs: track only the native opener accepted by this pair in this room.
            std::map<unsigned,unsigned> localSwitches;

            unsigned manualDepth=0,jump[2]{},stone[6]{},brazierUser[3]{};
            unsigned reelUntil=0,panel[8]{},pummel[2]{},lastB[2]{}; bool localDoor=false; 
            struct BossStart {unsigned lead=0,enemy=0;float x=0,y=0,z=0;} entry[2];
            struct BossPair {unsigned enemy=0,lead=0,mode=0,pos=0,start=0;} boss;
            struct Joint {
                uint32_t enemy=0,bank=0,start=0;
                float x=0,z=0;
                unsigned lead=0,phase=0,carry=0;
                bool kicks=false;
                unsigned impact=0;
                float hitX=0,hitZ=0,anchorX=0,anchorZ=0;
                unsigned pos=0,model=0;bool extended=false;
            } joint;
        } duo;
        bool isGene(const uint8_t *r,uint32_t a) {
            return inRam(a,0x1690) && rd32(r,a+0x214)==0x41d220 && inRam(rd32(r,a+0xf0),16);
        }

        // Only cCoreSave::ReelSlot[10] is personal. The game still owns
        // the unlock mask, money, capacity, orb counters and save format.
        struct ReelChoices {
            using Slots=std::array<uint8_t,10>;
            Slots second{};
            unsigned unlocked=0;
            bool ready=false,inside=false;
            static std::string file(){
                auto dir=std::getenv("KAMITE_MC_DIR");
                return std::string(dir?dir:"logs")+"/p2.reels";
            }
            bool valid(const Slots &s)const{
                unsigned used=0;
                for(auto id:s){
                    if(id==31)continue;
                    if(id>30 || !(unlocked&(1u<<id)) || (used&(1u<<id)))return false;
                    used|=1u<<id;
                }
                return true;
            }
            void store(){
                if(ready && valid(second))
                    std::ofstream(file(),std::ios::binary).write((const char*)second.data(),second.size());
            }
            void sync(uint8_t *r,unsigned save){
                if(inside || !save || !inRam(save,0x134))return;
                unsigned mask=rd32(r,save+0x130)&0x7fffffff;
                if(!mask)return;
                if(!ready || (unlocked&~mask)){
                    unlocked=mask;
                    std::memcpy(second.data(),r+save+0x98,10);
                    Slots saved{};
                    if(std::ifstream(file(),std::ios::binary).read((char*)saved.data(),10) && valid(saved))
                        second=saved;
                    ready=true;
                }else if(mask!=unlocked){
                    // Retail auto-equips new purchases in the first free space.
                    // Never copy a rearranged P1 slot into an occupied P2 slot.
                    for(unsigned i=0;i<10;i++){
                        unsigned id=r[save+0x98+i];
                        if(id>=31 || !((mask&~unlocked)&(1u<<id)))continue;
                        auto it=std::find(second.begin(),second.end(),31);
                        if(it!=second.end() && std::find(second.begin(),second.end(),id)==second.end())*it=uint8_t(id);
                    }
                    unlocked=mask;store();
                }
            }
            bool enter(uint8_t *r,unsigned save,Slots &old){
                if(!ready || inside || !save || !inRam(save,0xa2))return false;
                inside=true;
                std::memcpy(old.data(),r+save+0x98,10);
                std::memcpy(r+save+0x98,second.data(),10);
                return true;
            }
            void leave(uint8_t *r,unsigned save,const Slots &old,bool edit){
                Slots next{};
                std::memcpy(next.data(),r+save+0x98,10);
                std::memcpy(r+save+0x98,old.data(),10);
                inside=false;
                if(edit && next!=second && valid(next)){second=next;store();}
            }
        } reels;
        struct ReelRead {
            uint8_t *ram; unsigned save; ReelChoices::Slots old{};
            ReelRead(uint8_t *r,bool p2):ram(r),save(rd32(r,0x569b70)){
                if(!p2 || !reels.enter(r,save,old))ram=nullptr;
            }
            ~ReelRead(){if(ram)reels.leave(ram,save,old,false);}
        };
        #include "duo_runtime.inc"
        #include "coop_menu.inc"
        // Only persist values between rooms. Never retain object addresses,
        // temporary invulnerability or an active release across a load.
        struct Passage {
            bool pending=false;
            uint16_t from=0,hp=0;
            Meters meters{};
        } passage, resumePoint;
        // Only the fighting ring applies these rules. Fairies, training and
        // casino fights can load the same map without entering this routine.
        Passage beforeRing{};
        unsigned ringRoom=0;
        bool ringPending=false;
        void ringRules(uint8_t*r,R5900Context*c,PS2Runtime*){
            unsigned room=rd16(r,0x747a50),battle=GPR_U32(c,4);
            if((room<0x40 || (room>0x42 && room!=0x4e && room!=0x4f)) || !inRam(battle,0xbb0))return;
            if(!ringRoom && passage.pending && passage.from<=8)beforeRing=passage;
            ringRoom=room;ringPending=true;
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Ring rules "<<rd16(r,battle+0xb60)<<" map="<<std::hex<<room);
        }
        // r000 saves P1 before the dummy session. Keep a value-only copy of
        // P2 across the native warm-up, even if the training room reloads.
        struct Practice {
            bool saved=false,restore=false;
            uint32_t save=0;
            uint16_t hp=0;
            Meters pool{};
        } practice;
        void trainingEnter(uint8_t *r,R5900Context*,PS2Runtime*){
            if(rd16(r,0x747a50)!=0 || !pairReady(r) || !companion.ready || practice.saved)return;
            practice={true,false,rd32(r,0x569b70),rd16(r,duo.two+0x54a),companion.pool};
        }
        void trainingLeave(uint8_t *r,R5900Context*,PS2Runtime*){
            if(practice.saved && practice.save==rd32(r,0x569b70))practice.restore=true;
        }
        // ExtraGame (002c45a8) dispatches by the origin of the challenge,
        // even when multiple destinations reuse the same ring module.
        constexpr bool challengeArena(unsigned room){
            return (room>=0x040 && room<=0x045) || room==0x04c || room==0x04d ||
                   room==0x04e || room==0x04f; // cScenario_beginKurohukuBattle (002c4a70)
        }
        bool campaignRoom(unsigned room){
            constexpr unsigned last[]={0,5,7,5,9,9,8,4,6};
            unsigned stage=room>>8;
            return room<=0x008 || challengeArena(room) || room==0x110 || (stage>=1 && stage<=8 && (room&255)<=last[stage]);
        }
        // cCockGameOver is a single shared screen. Keep the second actor
        // out of Gene's normal update until the game reloads the checkpoint.
        static uint32_t retiredPartner=0,dyingActor=0;
        static unsigned deathWait=0;
        void partnerFrame(uint8_t *r,R5900Context &cpu) {
            const bool rescue=ghcoop::rescuePartner.exchange(false);
            if(!pairReady(r)||duo.joint.enemy||ghview::script(rd32(r,0x747a84)))ghview::inviteMask=0;
            updateJoint(r);updateBossPair(r);updateWheelTargets(r);
            if(ghview::endBar)ghview::endBar(r);
            ghview::side=ghview::next;
            const auto one=rd32(r,genePtr);
            const auto room=rd16(r,0x747a50);
            const auto flags=rd32(r,0x747a84);
            // r301 cR301CannonGame::Main, phases 1..4, ExecGameEnd step 2 releases P1.
            const auto game301=room==0x301?rd32(r,0x79e010):0u;
            auto phase301=game301 && inRam(game301,0xa0)?rd32(r,game301+0x94):0;
            bool cannon=phase301>=1 && (phase301<4 || (phase301==4 && rd32(r,game301+0x98)<2));
            if(room!=0x501 || !shipGame || shipGame!=rd32(r,0x7a09d0) ||
               !inRam(shipGame,0x39a) || r[shipGame+0x38c] || (rd32(r,0x747a24)&8))shipGame=0;
            const bool lost=(rd32(r,0x747a24)&8) || retiredPartner ||
                ((room==0x301 || room==0x501) && duo.room==room && one==duo.one &&
                 pairReady(r) && (rds16(r,one+0x54a)<=0 || rds16(r,duo.two+0x54a)<=0));
            if(lost)shipGame=0;
            cannon=!lost && (cannon || shipGame!=0);
            bool p2pilot=pilot.update(room,cannon,lost);
            if(ghcoop::secondPilot.exchange(p2pilot)!=p2pilot){
                ghcoop::inputs.consume();
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Pilot P2="<<p2pilot<<" room="<<std::hex<<room);
            }
            if(cannon!=ghview::cannonGame){
                targets.clear();hellPools.clear();hellGrabs[0]=hellGrabs[1]={};
                if((room==0x301 || room==0x501) && duo.room==room && duo.one==one && pairReady(r)){
                    duo.localDoor=!lost && !cannon;
                    duo.jump[0]=duo.jump[1]=0;
                    duo.previous=duo.reelPress=duo.axis=0;
                    duo.raw=0x80808080;
                    std::memset(duo.keys,0,sizeof duo.keys);
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Cannon active="<<cannon<<" phase="<<phase301);
                }
            }
            ghview::cannonGame=cannon;
            static const bool dualHeat=std::getenv("GHR_TEST_DUAL_HEAT") && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_DUO_TEST");
            static const bool dualReel=std::getenv("GHR_TEST_DUAL_REEL") && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_DUO_TEST");
            static const bool combatTest=std::getenv("GHR_TEST_COMBAT_REELS") && dualReel;
            if(dualHeat||(dualReel&&!combatTest)){
                auto t=duo.ticks;
                unsigned buttons=0;
                if(dualHeat && room==0x801 && t==85){float full=rdf(r,0x5cb000);wrf(r,0x5cb004,full);std::memcpy(companion.pool.heat+4,&full,4);}
                if(t>=100 && t<110)buttons=dualHeat?0x200:0x800;
                if(dualReel && ((t>=205 && t<215)||(t>=250 && t<260 && selecting(r,one))))buttons=0x4000;
                for(auto &pad:localmenu::naturalPads)pad=buttons?0x80800000u|buttons:0;
                if(dualHeat && std::getenv("GHR_TEST_PAUSE_HEAT")){
                    unsigned key=t>=45 && t<52?8u:t>=260 && t<270?0x2000u:0u;
                    localmenu::naturalPads[0]=0x80800000u|key;
                    if(t%30==0)KM_INFO(Game,"Heat pause "<<t<<" paused="<<ghview::paused[0]);
                }
                if(pairReady(r) && t%30==0){
                    float h;std::memcpy(&h,companion.pool.heat+4,4);
                    KM_INFO(Game,"PAIR t="<<t<<" heat="<<rdf(r,0x5cb004)<<","<<h<<" active="<<int(r[0x5cb010])<<","<<int(companion.pool.heat[16])<<" god="<<!!(rd32(r,one+0x15f4)&16)<<","<<!!(rd32(r,duo.two+0x15f4)&16)<<" wheel="<<selecting(r,one)<<","<<selecting(r,duo.two));
                }
            }
            // Test inputs only. No writes to guest memory or campaign state.
            static const bool natural=std::getenv("GHR_DUO_TEST") && std::getenv("GHR_NATURAL_TEST") && std::getenv("KAMITE_HEADLESS");
            if(natural){
                static unsigned frame=0;
                ++frame;
                for(unsigned i=0;i<2;++i){
                    auto &out=localmenu::naturalPads[i];
                    if(!pairReady(r)||duo.room!=room||duo.one!=one){out=0;continue;}
                    auto obj=i?duo.two:one, pos=rd32(r,obj+0xf0);
                    float x=rdf(r,pos),z=rdf(r,pos+8),nearby=999;
                    int hp=0;
                    for(auto &[em,f]:targets){
                        if(duo.ticks-f.seen>4 || !inRam(em,0x1690) || rds16(r,em+0x54a)<=0)continue;
                        auto ep=rd32(r,em+0xf0);
                        if(!inRam(ep,12))continue;
                        float dx=x-rdf(r,ep),dz=z-rdf(r,ep+8);
                        float d=std::sqrt(dx*dx+dz*dz);
                        if(d<nearby){nearby=d;hp=rd16(r,em+0x54a);}
                    }
                    unsigned t=frame+i*5, keys=0, ly=128, lx=128;
                    if(cannon){if(!i && t%8<3)keys=0x8000;}
                    else if(!ghview::script(flags) && (room==0x104 || room==0x301)){
                        if(nearby>2 && (room==0x104 || z>53))ly=0;
                        if(room==0x301 && nearby>4 && z>53){
                            float yaw=rdf(r,obj+0x104);
                            float delta=std::sin(yaw)*(-z+52)+std::cos(yaw)*x;
                            if(std::abs(delta)>1.2f)lx=delta>0?240:16;
                        }
                        if(nearby<3){
                            if(t%8<4)keys|=0x8000;
                            if(!combatTest && t%80<5)keys|=0x200;
                        }
                        // Never mash B at a scenario node. The same button that
                        // finishes a stunned enemy can reopen the instruction panel.
                        if(nearby<3 && t%17<4)keys|=0x2000;
                        if(!combatTest && nearby<2.5f && (t+i*180)%420<6)keys=0x800;
                        if(combatTest && nearby<6 && !duo.reelStart)duo.reelStart=frame;
                        if(combatTest && duo.reelStart && frame-duo.reelStart<10)keys=0x800;
                        if(selecting(r,obj))keys=(combatTest?frame:t)%14<6?0x4000:0;
                    }
                    out=(ly<<24)|(lx<<16)|keys;
                    if(frame%61==0)KM_INFO(Game,"NAT room="<<std::hex<<room<<" flags="<<flags<<" cam="<<ghview::side<<" keys="<<keys<<std::dec<<" phase="<<phase301<<" p="<<i+1<<" x="<<x<<" z="<<z<<" hp="<<rds16(r,obj+0x54a)<<" yaw="<<rdf(r,obj+0x104)<<" dist="<<nearby<<" enemy="<<hp);
                }
            }
            constexpr uint32_t status=0x747a24, gameOver=8;
            const bool trace=std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_DEFEAT");
            static unsigned testRound=0;
            // A scripted teardown can remove Gene before the normal door flag.
            // Retain only the last live values, never a pointer into the outgoing room.
            const bool protectedRoom=room==0x301 || room==0x501 || room==0x805 || room==0x806 || room==0x801;
            if(room==0x20 || retiredPartner || (rd32(r,status)&gameOver)){
                // A solo boat retry never enters the two-actor death branch.
                // Keep the embarkation snapshot only until disembarking or quitting.
                resumePoint={};
                if(room==0x501 || room==0x301)passage={};
            }else if((protectedRoom || room==0x500) && duo.room==room && duo.one==one &&
                     !cannon && !ghview::script(flags) && companion.ready && pairReady(r) &&
                     rds16(r,one+0x54a)>0 && rds16(r,duo.two+0x54a)>0){
                resumePoint={true,room,rd16(r,duo.two+0x54a),companion.pool};
            }else if(resumePoint.pending && room!=resumePoint.from && campaignRoom(room) &&
                     !(resumePoint.from==0x500 && (room==0x501 || room==0x502)) &&
                     !(resumePoint.from==0x805 && room==0x806)){
                resumePoint={};
            }
            if(ringRoom && room!=ringRoom && !(flags&0x02000000u)){
                if(room<=8)passage=beforeRing;
                beforeRing={};ringRoom=0;ringPending=false;
            }
            if(room==0x20){reels={};practice={};passage={};localmenu::deckReady=false;retiredPartner=dyingActor=0;}
            if(retiredPartner){
                if(trace){
                    static unsigned frames=0;
                    if(frames++%60==0)KM_INFO(Game,"Continue state="<<rd16(r,0x464112)<<" choice="<<int(r[0x464110])<<" flags="<<std::hex<<rd32(r,status)<<" stop="<<rd32(r,0x747a78)<<" active="<<flags);
                }
                if(dyingActor){
                    if(rd32(r,status)&gameOver)dyingActor=0;
                    else if(isGene(r,dyingActor) && ++deathWait<600)return;
                    else{
                        // A suspended actor must not leave both controls disabled.
                        if(trace)KM_INFO(Game,"Defeat fallback");
                        wr32(r,status,rd32(r,status)|gameOver);
                        dyingActor=0;
                    }
                }
                if((rd32(r,status)&gameOver) || !isGene(r,one) || rds16(r,one+0x54a)<=0 ||
                    (flags&0x6a000000u) || (rd32(r,0x747a78)&0xc2000000u))return;
                retiredPartner=0;
                if(trace)KM_INFO(Game,"Continue resumed room="<<std::hex<<room);
            }
            if(duo.room==room && duo.one==one && pairReady(r) && !(flags&0x02000000u)){
                // Copy only the initial conditions after ApplyRingRules, once per
                // bout. Both players then spend their own HP, tension and orbs.
                if(ringPending && room==ringRoom && companion.ready){
                    auto save=rd32(r,0x569b70);
                    if(save && inRam(save,0xb0) && rds16(r,one+0x54a)>0){
                        wr16(r,duo.two+0x548,rd16(r,one+0x548));
                        wr16(r,duo.two+0x54a,rd16(r,one+0x54a));
                        companion.pool.read(r,save);
                        ringPending=false;
                        if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Ring ready hp="<<rd16(r,duo.two+0x54a));
                    }
                }
                if(trace && duo.ticks==100 && testRound<2){
                    wr16(r,(testRound?one:duo.two)+0x54a,0);
                    ++testRound;
                }
                if(trace && duo.ticks==100 && testRound==2 && rds16(r,one+0x54a)>0 && rds16(r,duo.two+0x54a)>0){
                    // Third round exercises an actual enemy hit while both are alive.
                    wr16(r,one+0x54a,1);wr16(r,duo.two+0x54a,1);
                    ++testRound;
                }
                const auto hp1=rds16(r,one+0x54a),hp2=rds16(r,duo.two+0x54a);
                if(hp1<=0 || hp2<=0 || (rd32(r,status)&gameOver)){
                    if(trace)KM_INFO(Game,"Shared defeat hp="<<hp1<<","<<hp2<<" room="<<std::hex<<room);
                    // Run a single retail mode-2 death, including its sound,
                    // rank penalty and timer. Preserve the native phase if set.
                    deathWait=0;
                    dyingActor=(rd32(r,status)&gameOver)?0:(hp1<=0?one:duo.two);
                    if(dyingActor && r[dyingActor+0x2f4]!=2)wr32(r,dyingActor+0x2f4,2);
                    retiredPartner=duo.two;
                    duo={};passage={};resumePoint={};companion={};targets.clear();hellPools.clear();hellGrabs[0]=hellGrabs[1]={};
                    // The deck belongs to the campaign, not to the dead actor.
                    ghview::side=ghview::next=0;
                    ghcoop::inputs.consume();
                    return;
                }
            }
            // Same-room transitions retain the two actor addresses, unlike
            // stage loads. Wait until the retail door has placed the lead.
            if(duo.room==room && duo.one==one && pairReady(r)){
                // Later maps can reposition only the story actor in an event,
                // without passing through cDoor. Follow only that discontinuity.
                if(room>8 && room!=0x40)practice={};
                if(!room && practice.restore && companion.ready && !(flags&0x02000000u)){
                    if(practice.save==rd32(r,0x569b70) && practice.hp){
                        auto &bank=companion.pool;
                        std::memcpy(bank.orbs,practice.pool.orbs,sizeof bank.orbs);
                        std::memcpy(bank.rank,practice.pool.rank,sizeof bank.rank);
                        std::memcpy(bank.heat+4,practice.pool.heat+4,4);
                        bank.heat[16]=0;
                        wr16(r,duo.two+0x54a,std::min(practice.hp,rd16(r,duo.two+0x548)));
                        duo.localDoor=true;
                    }
                    practice={};
                }
                if(room<=8){
                    // cScenario_beginCasinoBattle sets bit 27 after placing the
                    // story actor. Wait for the transition before moving P2.
                    const bool battle=(rd32(r,status)&0x08000000u)!=0;
                    if(battle!=duo.casinoBattle){
                        duo.casinoBattle=battle;
                        duo.localDoor=true;
                    }
                    // Retail skill and roulette unlocks live in the shared
                    // campaign save. Mirror only capacity increases, never
                    // replace either player's current HP or spent orbs.
                    auto save=rd32(r,0x569b70);
                    if(!room && inRam(save,0x158) && companion.ready){
                        unsigned maxHp=rd16(r,one+0x548),oldMax=rd16(r,duo.two+0x548);
                        if(duo.shopHp && maxHp>duo.shopHp && maxHp>oldMax && maxHp<0x8000 && oldMax){
                            unsigned hp=rd16(r,duo.two+0x54a);
                            wr16(r,duo.two+0x548,maxHp);
                            if(hp)wr16(r,duo.two+0x54a,std::min(maxHp,hp+maxHp-oldMax));
                        }
                        unsigned capacity=r[save+0x156];
                        if(duo.shopOrbs && capacity>duo.shopOrbs && capacity<=sizeof companion.pool.orbs)
                            for(unsigned k=duo.shopOrbs;k<capacity;++k)companion.pool.orbs[k]=r[save+0xa8+k];
                        duo.shopHp=maxHp;duo.shopOrbs=capacity;
                    }
                }
                if(room<=8 || challengeArena(room) || (room>=0x300 && room<=0x806)){
                    auto a=rd32(r,one+0xf0),b=rd32(r,duo.two+0xf0);
                    if(flags&0x02000000u)duo.escort=false;
                    else if((flags&0x20000000u) || r[one+0x2f4]==6){
                        if(!duo.escort)std::memcpy(duo.beforeEvent,r+a,12);
                        duo.escort=true;
                    }else if(duo.escort && !ghview::script(flags) && !(rd32(r,0x747a78)&0xc2000000u)){
                        duo.escort=false;
                        float shift=0,separation=0;
                        for(unsigned k=0;k<3;k++){
                            float pos=rdf(r,a+4*k),delta=pos-duo.beforeEvent[k],gap=pos-rdf(r,b+4*k);
                            shift+=delta*delta;separation+=gap*gap;
                        }
                        // The downhill ambush closes the path at z=116.15 without
                        // moving P1. A trailing partner can keep running into that wall.
                        const bool outsideAmbush=room==0x301 && duo.beforeEvent[2]>=108.f &&
                            duo.beforeEvent[2]<=112.f && rdf(r,a+8)<115.f && rdf(r,b+8)>=115.f;
                        if(outsideAmbush && std::getenv("GHR_DUO_TEST"))
                            KM_INFO(Game,"Ambush regroup 301 z="<<rdf(r,a+8)<<","<<rdf(r,b+8));
                        if((outsideAmbush || (shift>16.f && separation>16.f)) && rds16(r,duo.two+0x54a)>0)
                            duo.localDoor=true;
                    }
                }
                // Consume manual requests once, never queue them across pause,
                // death, room transitions, scripted sequences or a solo minigame.
                const bool automatic=duo.circusReturn && room==0x301;
                const bool freePair=!cannon && !ghview::script(flags) && !(flags&0x8000u) &&
                    !(rd32(r,0x747a78)&0xc2000000u) && !ghview::paused[0] && !ghview::paused[1] &&
                    !duo.joint.enemy && !duo.boss.enemy;
                if((automatic || rescue) && freePair){
                    auto two=duo.two;
                    auto busy=[&](unsigned pl){
                        return r[pl+0x2f4]==6 || ghview::finishing(rd16(r,pl+0x2f4)) ||
                            rd32(r,pl+0x698)!=0 || selecting(r,pl);
                    };
                    auto a=rd32(r,one+0xf0),b=rd32(r,two+0xf0);
                    if(!busy(one) && !busy(two) && a && b && a!=b && inRam(a,16) && inRam(b,16) &&
                       std::isfinite(rdf(r,a)) && std::isfinite(rdf(r,a+4)) && std::isfinite(rdf(r,a+8))){
                        duo.circusReturn=false;
                        KM_INFO(Game,"Regroup "<<(automatic?"circus":"shortcut")<<" room="<<std::hex<<room<<std::dec
                            <<" z="<<rdf(r,a+8)<<","<<rdf(r,b+8)<<" hp="<<rds16(r,two+0x54a));
                        // Use the same grounded destination as a local door. A
                        // lateral offset can put P2 on the wrong side of a gate.
                        std::memcpy(r+b,r+a,16);
                        wrf(r,two+0x104,rdf(r,one+0x104));
                        std::memcpy(r+two+0x490,r+b,16);
                        std::memset(r+two+0x550,0,12);
                    }
                }
                if((flags&0x02008000u)&&rd16(r,0x583ed4)==0xffff)duo.localDoor=true;
                else if(duo.localDoor && !cannon && !ghview::script(flags) && !(rd32(r,0x747a78)&0xc2000000u)){
                    duo.localDoor=false;
                    const auto a=rd32(r,one+0xf0),b=rd32(r,duo.two+0xf0);
                    if(a!=b){
                        auto yaw=rdf(r,one+0x104);
                        std::memcpy(r+b,r+a,16);
                        wrf(r,duo.two+0x104,yaw);
                        std::memcpy(r+duo.two+0x490,r+b,16);
                        std::memset(r+duo.two+0x550,0,12);
                        if(passage.pending && passage.from==room)passage={};
                        KM_INFO(Game,"Partner through local door "<<std::hex<<room);
                    }
                }
            }
            if((flags&0x02000000) && duo.room==room && pairReady(r) && companion.ready && !passage.pending){
                passage={true,room,rd16(r,duo.two+0x54a),companion.pool};
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_ROOMS") && (flags&0x02000000)){
                // Select Continue on the shared route map in the isolated room test.
                auto sub=rd32(r,0x3bd930);
                if(inRam(sub,0xf20)&&rd32(r,sub+0x48)==3&&rd16(r,sub+0x50)==5)
                    wr16(r,sub+0x860,1);
            }
            if((protectedRoom || challengeArena(room)) && duo.room==room && duo.two && !isGene(r,duo.two) &&
               !cannon && !ghview::script(flags) && !(rd32(r,status)&gameOver)){
                targets.clear();hellPools.clear();hellGrabs[0]=hellGrabs[1]={};
                duo={};
            }
            if(!campaignRoom(room)||!isGene(r,one)){duo={};return;}
            if(room!=duo.room && std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Duo room "<<std::hex<<room);
            if(room!=duo.room||one!=duo.one){ghview::arrival={};duo={};duo.one=one;duo.room=room;}
            // The tutorial pauses both actor ticks. Feed its native confirm/cancel
            // mask from a fresh P2 press while the shared page is waiting.
            auto game=rd32(r,0x3bd6e8);
            if(duo.guideOwner && duo.two && inRam(game,0x1ae0) && r[game+0x1ad8]){
                auto pad=ghcoop::inputs.consume();
                auto pressed=pad.pressed[1]&0x6000;
                ++duo.guideAge;
                if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_GUIDE") && duo.guideAge==95)pressed=0x4000;
                if(pressed && r[game+0x1ad8]==3){
                    wr32(r,padBase+0x1a0,rd32(r,padBase+0x1a0)|0x10000000u);
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"GUIDE close P2");
                }
            }else duo.guideAge=0;
            if(room==0 && duo.two && std::getenv("GHR_DUO_TEST") && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_SHOP_PAIR")){
                static unsigned attempt=0;
                auto sub=rd32(r,0x3bd930);
                if(inRam(sub,0xf20)){
                    ++attempt;
                    if(attempt==70)queueCall(cpu,0x160020,{sub,7,0,1});
                    if(attempt%30==0)KM_INFO(Game,"Shop check "<<attempt<<" kind="<<rd32(r,sub+0x48)<<" state="<<rd16(r,sub+0x50)<<" page="<<int(r[sub+0xc9a])<<" actor="<<std::hex<<rd32(r,sub+0xe18));
                }
            }
            if(rd32(r,0x747a78)&0xc2000000u)return;
            if(!duo.tried){
                if(cannon || (flags&0x6a000000u) || (rd32(r,status)&gameOver) ||
                   r[one+0x2f4]==6 || rds16(r,one+0x54a)<=0)return;
                const unsigned delay=duo.spawnRetries>=4?120u:30u;
                if(++duo.age<delay)return;
                if(duo.spawnRetries<4 && std::getenv("KAMITE_HEADLESS") &&
                   std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_BUSY_POOL")){
                    duo.poolBusy();
                    KM_INFO(Game,"Pool busy test "<<duo.spawnRetries);
                    return;
                }
                if(resumePoint.pending && !passage.pending &&
                   ((protectedRoom && resumePoint.from==room) ||
                    (room==0x502 && resumePoint.from==0x500) ||
                    (room==0x806 && resumePoint.from==0x805)))
                    passage=resumePoint;
                duo.tried=true;
                companion={};targets.clear();hellPools.clear();hellGrabs[0]=hellGrabs[1]={};
                const uint32_t save=rd32(r,0x569b70);
                if(inRam(save,0xb0)){
                    companion.pool.read(r,save);companion.ready=true;
                    if(std::getenv("GHR_TEST_METERS")){
                        const float full=120.f;
                        std::memcpy(companion.pool.heat+4,&full,4);
                        companion.pool.orbs[1]=0;
                    }
                }
                KM_INFO(Game,"DUO allocating 1="<<std::hex<<one<<" kind="<<rd16(r,one+0x2fe));
                queueCall(cpu,0x30fa98,{0x100,0xffff},[r,one](uint32_t two,R5900Context &c){
                    if(two && !inRam(two,0x1690))return;
                    if(two)KM_INFO(Game,"DUO factory 2="<<std::hex<<two<<" vt="<<rd32(r,two+0x214)<<" model="<<rd32(r,two+0x304));
                    // A busy actor pool can return null during an encounter load.
                    // Retry only a rejected allocation, never a partially built actor.
                    if(duo.one!=one || duo.room!=rd16(r,0x747a50) || duo.two)return;
                    if(!two){duo.poolBusy();return;}
                    if(!inRam(two,0x1690)||two==one||rd32(r,two+0x214)!=0x41d220)return;
                    duoskin::pending=two;
                    queueCall(c,0x107f58,{two},[r,one,two](uint32_t ok,R5900Context &){
                        if(duo.one!=one || duo.room!=rd16(r,0x747a50) || duo.two)return;
                        wr32(r,genePtr,one);
                        KM_INFO(Game,"DUO init "<<ok<<" valid="<<isGene(r,two)<<" pos="<<std::hex<<rd32(r,two+0xf0)<<" coat="<<rd32(r,two+0x68c));
                        if(!ok||!isGene(r,two)||!isGene(r,one))return;
                        const auto a=rd32(r,one+0xf0),b=rd32(r,two+0xf0);
                        if(a==b)return;
                        const float yaw=rdf(r,one+0x104);
                        std::memcpy(r+b,r+a,16);
                        wrf(r,b,rdf(r,a)+1.4f*std::cos(yaw));
                        wrf(r,b+8,rdf(r,a+8)-1.4f*std::sin(yaw));
                        const bool narrow=duo.room<=0x008 || challengeArena(duo.room) || duo.room==0x405 || duo.room==0x407 || duo.room==0x501 || duo.room==0x600 ||
                                          duo.room==0x604 || duo.room==0x608;
                        if(narrow || (passage.pending && (passage.from>>8)==(duo.room>>8))){
                            // The landing pad can be narrower than two bodies.
                            // Start inside the doorway along P1's facing vector.
                            wrf(r,b,rdf(r,a)+0.32f*std::sin(yaw));
                            wrf(r,b+8,rdf(r,a+8)+0.32f*std::cos(yaw));
                        }
                        if(std::getenv("GHR_DUO_INTERCEPT")){
                            wrf(r,b,rdf(r,a)+0.95f*std::sin(yaw));
                            wrf(r,b+8,rdf(r,a+8)+0.95f*std::cos(yaw));
                        }
                        wrf(r,two+0x104,yaw);
                        std::memcpy(r+two+0x490,r+b,16);
                        auto hp=rd16(r,two+0x548);
                        if(passage.pending && passage.hp && passage.hp<=0x7fff){
                            auto &m=companion.pool;
                            const auto story=rd32(r,0x5e8658);
                            // checkBattle 799320 grants the transformation before
                            // spawning P2. Keep the freshly read meters on entry only.
                            bool grant=duo.room==0x801 && passage.from!=0x801 &&
                                story && inRam(story,8) && (rd32(r,story+4)&0x80000000u);
                            if(!grant){
                                hp=std::min(hp,passage.hp);
                                std::memcpy(m.orbs,passage.meters.orbs,sizeof m.orbs);
                                std::memcpy(m.heat+4,passage.meters.heat+4,4);
                            }
                            std::memcpy(m.rank,passage.meters.rank,sizeof m.rank);
                            m.heat[16]=0;

                            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Carry to "<<std::hex<<duo.room<<std::dec<<" hp="<<hp);
                        }
                        passage={};
                        wr16(r,two+0x54a,hp);
                        duo.two=two;
                        wheel.init(r);legend[0]=legend[1]={};promptBank={};
                        if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Wheel banks "<<std::hex<<wheel.hud);

                        KM_INFO(Game,"DUO shapes "<<std::hex<<rd32(r,one+0x5b0)<<" "<<rd32(r,two+0x5b0)<<" hurt "<<rd32(r,one+0x678)<<" "<<rd32(r,two+0x678));
                    });
                });
                return;
            }
            const auto two=duo.two;
            if(!two||!isGene(r,two))return;
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_LOCAL_DOOR") && duo.ticks==90){
                const auto door=0x583ec0u;
                wr16(r,door+0x14,0xffff);
                wrf(r,door+4,-13.1f);wrf(r,door+8,0.72f);wrf(r,door+12,-34.45f);wrf(r,door+16,3.14159f);
                r[door+0x16]=0xff;r[door+0x17]=0;wr32(r,door+0x18,0);r[door+0x3a]=0;
                queueCall(cpu,0x1fff80,{door});
            }
            // In isolated probes let the real room scripts process victory and return.
            if(std::getenv("GHR_DUO_TEST") && std::getenv("KAMITE_HEADLESS") &&
               std::getenv("GHR_TEST_ARENA_RETURN") && std::getenv("GHR_TEST_ROOMS")){
                auto core=rd32(r,0x569b70);
                if(inRam(core,0x24)){
                    static unsigned previousGold=~0u;
                    unsigned gold=rd32(r,core+0x20);
                    if(gold!=previousGold || duo.ticks==30 || duo.ticks==160 || duo.ticks==360){
                        KM_INFO(Game,"Arena balance room="<<std::hex<<room<<" core="<<core<<std::dec<<" tick="<<duo.ticks<<" gold="<<gold);
                        previousGold=gold;
                    }
                    if(duo.ticks==59 && (room==0x42 || room==0x41) && rd32(r,0x79baa8)==0x3c02007a){
                        auto id=rd32(r,0x79c804);
                        unsigned rank=0;
                        while(rank<5 && rds16(r,core+0x1c)>=int(rd32(r,0x3bf160+rank*4)))++rank;
                        rank=rank<3?rank+1:5; // cCoreSave level conversion at 001fa06c
                        if(id<9)KM_INFO(Game,"Arena prize id="<<id<<" rank="<<rank<<" gold="<<rd32(r,0x79c648+24*id+4*rank));
                    }
                }
                static bool leftHub=false;
                if(room==0x100 && duo.ticks==100 && !leftHub && std::getenv("GHR_TEST_CASINO_HUB")){
                    leftHub=true;
                    bool ok=debug_tools::jumpTo(r,&cpu,g_runtime,0,0);
                    KM_INFO(Game,"Casino test entry "<<ok);
                    return;
                }
                if(challengeArena(room) && duo.ticks==60){
                    auto scene=rd32(r,0x3c2f84);
                    if(inRam(scene,0x20))KM_INFO(Game,"Arena victory test "<<std::hex<<room<<" scenario return="<<rd16(r,scene+0x16));
                    if((room==0x44 || room==0x42 || room==0x41) && rd32(r,0x79baa8)==0x3c02007a){
                        // Simulate only the objective. Let PetitDevilId calculate and pay the prize.
                        auto challenge=rd32(r,0x79c800), id=rd32(r,0x79c804);
                        if(inRam(challenge,0x20) && inRam(scene,0x20) && r[scene+0x14]==1 &&
                           ((room==0x42 && id==0) || (room==0x44 && id==1) || (room==0x41 && id==3))){
                            auto goal=rd32(r,challenge), check=rd32(r,0x79c620+4*id);
                            if(check==0x79bb24 && inRam(goal,0x65c))r[goal+0x65b]=1;
                            else if(check==0x79badc || check==0x79bb04 || check==0x79baf0 || check==0x79bb3c)
                                r[challenge+0x14]=check==0x79badc?4:check==0x79bb04?6:2;
                            KM_INFO(Game,"Test challenge goal "<<id<<" check="<<std::hex<<check);
                        }
                    }
                    queueCall(cpu,kDefeatAll,{});
                }
                if(room==0x4f && duo.ticks>=45 && duo.ticks<250 && duo.ticks%15==0){
                    for(auto &it:targets){
                        auto enemy=it.first;
                        if(!inRam(enemy,0x1700) || rd16(r,enemy+0x2fe)<0x200 || rd16(r,enemy+0x2fe)>=0x300 ||
                           rds16(r,enemy+0x54a)<=0)continue;
                        KM_INFO(Game,"Test casino foe "<<std::hex<<enemy);
                        wr16(r,enemy+0x54a,0);
                    }
                }
            }
            if(std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_DUO_TEST") &&
               std::getenv("GHR_TEST_CIRCUS_RESCUE")){
                if(room==0x100 && duo.ticks==65)ghcoop::rescuePartner.store(true);
                if(room==0x301 && duo.ticks==45){
                    // A direct room jump skips the key pickup task that normally
                    // schedules the return encounter. Run its retail task.
                    queueCall(cpu,0x2c3890,{rd32(r,0x3c2f84),0x79a248,0xffffffffu});
                }
                if(room==0x301 && duo.ticks==65){
                    auto story=rd32(r,0x5e8658);
                    if(story && inRam(story,8))wr32(r,story+4,rd32(r,story+4)|0x08000000u);
                    queueCall(cpu,0x2c3118,{0x5fea60,6},[r,one](uint32_t node,R5900Context &ctx){
                        if(node && inRam(node,0x54) && rd16(r,node+0x36)==6){
                            wr32(r,node+0x50,rd32(r,node+0x50)|0x80000000u);
                            auto pos=rd32(r,one+0xf0);
                            queueCall(ctx,0x2c0e78,{node,pos},[r,pos,one](uint32_t,R5900Context &){
                                std::memcpy(r+one+0x490,r+pos,16);
                                KM_INFO(Game,"Test circus zone 6 at "<<rdf(r,pos)<<","<<rdf(r,pos+4)<<","<<rdf(r,pos+8));
                            });
                        }
                    });
                }
            }
            if(room!=0x100 && duo.ticks==90 && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_BOSS_B")){
                for(auto [enemy,f]:targets){
                    if(!inRam(enemy,0x700) || duo.ticks-f.seen>4)continue;
                    unsigned kind=rd32(r,enemy+0x564),cb=bossCallback(kind);
                    KM_INFO(Game,"Boss probe room="<<std::hex<<room<<" actor="<<rd16(r,enemy+0x2fe)<<" emNo="<<kind<<" cb="<<cb);
                    if(!cb && room==0x504 && kind==0x250 && rd16(r,enemy+0x2fe)==0x260 && std::getenv("GHR_TEST_BOSS_FORM")){
                        wr32(r,enemy+0x564,0x260);cb=bossCallback(0x260);
                    }
                    if(!cb)continue;
                    auto lead=std::getenv("GHR_TEST_SECOND_LEAD")?two:one;
                    auto guest=lead==one?two:one;
                    auto p=rd32(r,lead+0xf0),q=rd32(r,guest+0xf0);
                    wrf(r,q,rdf(r,p)+.8f);wrf(r,q+4,rdf(r,p+4));wrf(r,q+8,rdf(r,p+8));
                    wr32(r,genePtr,lead);
                    queueCall(cpu,cb,{enemy},[r,lead,one](uint32_t,R5900Context &){
                        wr32(r,genePtr,one);
                        KM_INFO(Game,"Boss native state "<<std::hex<<rd32(r,lead+0x2f4));
                    });
                    break;
                }
            }
            if(room==0x801 && !dualHeat && duo.ticks==90 && std::getenv("KAMITE_HEADLESS") &&
               std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_FINAL_PAIR")){
                for(auto [enemy,f]:targets){
                    if(!inRam(enemy,0x1690) || duo.ticks-f.seen>4)continue;
                    KM_INFO(Game,"Pair test kind="<<std::hex<<rd16(r,enemy+0x2fe)<<" hp="<<std::dec<<rds16(r,enemy+0x54a));
                    if(rd16(r,enemy+0x2fe)!=0x26a)continue;
                    unsigned side=std::getenv("GHR_TEST_SECOND_LEAD")?0:1;
                    auto lead=side?one:two;
                    queueCall(cpu,0x129718,{lead,enemy,0x26},[r,lead,enemy,side](uint32_t,R5900Context &ctx){
                        unsigned mode=rd16(r,lead+0x2f4);
                        KM_INFO(Game,"Pair test mode="<<std::hex<<mode<<" eligible="<<canJoin(r,side,enemy));
                        if(!std::getenv("GHR_TEST_LATE_JOIN") && mode==0x4200 && canJoin(r,side,enemy))partnerAction(r,&ctx,g_runtime,side,enemy,mode);
                    });
                    break;
                }
            }
            if(room==0x801 && duo.ticks==330 && std::getenv("KAMITE_HEADLESS") &&
               std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_FINAL_PAIR") && std::getenv("GHR_TEST_LATE_JOIN")){
                unsigned side=std::getenv("GHR_TEST_SECOND_LEAD")?0:1;
                auto lead=side?one:two,enemy=rd32(r,lead+0x694);
                if(enemy && rd16(r,lead+0x2f4)==0x4200){
                    KM_INFO(Game,"Late test phase="<<int(r[lead+0x2f6])<<" left="<<rds16(r,lead+0x568)<<" eligible="<<canJoin(r,side,enemy));
                    if(canJoin(r,side,enemy))partnerAction(r,&cpu,g_runtime,side,enemy,0x4200);
                }
            }
            if(room==0x40 && duo.ticks==180 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_RING"))
                queueCall(cpu,kDefeatAll,{});
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_ROOMS") && duo.ticks==160){
                unsigned dest=room==0x100?0x101:room==0x101?0x102:room==0x102?0x105:room==0x105?0x104:0;
                if(std::getenv("GHR_TEST_BOAT"))dest=room==0x100?0x301:0;
                if(std::getenv("GHR_TEST_RING"))dest=room==0x100?0x40:0;
                if(std::getenv("GHR_TEST_DOOR3"))dest=room==0x100?0x102:0;
                // Isolated smoke tests only. A comma-separated path of room IDs in hex.
                if(auto path=std::getenv("GHR_TEST_ROUTE")){
                    static unsigned step=0;
                    dest=0;
                    for(unsigned k=0;*path && k<=step;k++){
                        char *next=nullptr;
                        unsigned long value=std::strtoul(path,&next,16);
                        if(next==path || (*next && *next!=',') || value>0x806 || !campaignRoom(value))break;
                        if(k==step){dest=unsigned(value);++step;break;}
                        if(!*next)break;
                        path=next+1;
                    }
                    if(!dest)KM_INFO(Game,"Duo route end "<<std::hex<<room);
                }
                if(dest || (room==0x100 && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_SHOP_PAIR"))){
                    if(room==0x100)wr16(r,two+0x54a,73);
                    // Debug room jumps skip r806's victory script. Supply its
                    // costume change for isolated tests only.
                    if(room==0x806 && dest==0x801 && std::getenv("KAMITE_HEADLESS") &&
                       std::getenv("GHR_TEST_FINAL_PAIR")){
                        auto save=rd32(r,0x569b70);
                        if(save && inRam(save,0xb0))r[save+0xae]|=1;
                    }
                    // The debug jump table lacks most ring destinations.
                    // Exercise the game's own invitation and casino transitions.
                    if(std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_INVITE") && challengeArena(dest)){
                        auto scenario=rd32(r,0x3c2f84);
                        if(inRam(scenario,0x20)){
                            float yaw=rdf(r,one+0x104);
                            if(dest==0x4f)queueCall(cpu,0x2c4a70,{scenario});
                            else queueCall(cpu,0x2c45a8,{scenario,dest,rd32(r,one+0xf0)}, {}, &yaw);
                            KM_INFO(Game,"Duo invite from "<<std::hex<<room<<" target "<<dest);
                        }
                        return;
                    }
                    bool ok=debug_tools::jumpTo(r,&cpu,g_runtime,dest,0);
                    KM_INFO(Game,"Duo jump "<<std::hex<<dest<<" ok="<<ok);
                }
            }
            if(duo.ticks==12 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_PREVIEW")){
                auto hud=rd32(r,0x3bd6e8);
                if(inRam(hud,0x1dc0))queueCall(cpu,0x146978,{hud+0x1cb0,1,1});
            }
            if(duo.ticks==30 && std::getenv("GHR_DUO_TEST") && (std::getenv("GHR_TEST_GUIDE") || std::getenv("GHR_TEST_GATE"))){
                auto q=rd32(r,two+0xf0);
                bool gate=std::getenv("GHR_TEST_GATE")!=nullptr;
                bool fence=gate&&std::getenv("GHR_TEST_FENCE");
                if(fence){
                    auto a=rd32(r,one+0xf0);wrf(r,a,-4.05f);wrf(r,a+8,29.9f);
                    wrf(r,one+0x104,2.56846f);std::memcpy(r+one+0x490,r+a,16);
                    wrf(r,q+4,0.72f);
                }
                wrf(r,q,fence?-12.95f:gate?-11.f:-3.39f);wrf(r,q+8,fence?-27.f:gate?-11.f:19.1f);
                std::memcpy(r+two+0x490,r+q,16);
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_STREET")){
                auto q=rd32(r,two+0xf0);
                auto start=[&](float x,float y,float z,float angle){
                    wrf(r,q,x);wrf(r,q+4,y);wrf(r,q+8,z);wrf(r,two+0x104,angle);
                    std::memcpy(r+two+0x490,r+q,16);
                };
                if(duo.ticks==30)start(-13.1f,0.72f,-34.45f,3.14159f);
                if(duo.ticks==75 && std::getenv("GHR_TEST_SALOON"))start(-2.65f,0.72f,-23.7f,3.14159f);
                if(duo.ticks%60==0){
                    KM_INFO(Game,"STREET flags="<<std::hex<<rd32(r,0x747a84)<<","<<rd32(r,0x747a78)<<","<<rd32(r,0x747a8c));
                    auto a=rd32(r,0x5869f0);
                    for(int i=0;i<128 && inRam(a,12);++i,a=rd32(r,a+4)){
                        auto e=rd32(r,a+8);
                        if(!inRam(e,0x1700)||rd16(r,e+0x2fe)<0x200||rd16(r,e+0x2fe)>=0x300)continue;
                        auto pos=rd32(r,e+0xf0);if(!inRam(pos,12))continue;
                        KM_INFO(Game,"STEM "<<std::hex<<e<<" type="<<rd32(r,e+0x564)<<" m="<<rd32(r,e+0x2f4)<<" f="<<rd32(r,e+0x250)<<" dist2="<<std::dec<<rdf(r,e+0x618)<<" dev="<<int(r[e+0x614])<<std::dec<<" hp="<<rd16(r,e+0x54a)<<" alpha="<<rdf(r,e+0x24c)<<" xz="<<rdf(r,pos)<<","<<rdf(r,pos+8));
                    }
                }
            }
            if((duo.ticks==45 || duo.ticks==210) && std::getenv("GHR_TEST_DUST") &&
               std::getenv("GHR_DUO_TEST") && std::getenv("KAMITE_HEADLESS"))
                queueCall(cpu,0x306528,{0x58,42,0,0,0xffffffffu,0xffffffffu});
            // Repeatable isolated HP hit, while the first player remains in the street.
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_BOTH") && duo.ticks>=50 && duo.ticks<=125){
                unsigned i=0;
                for(auto &it:targets){
                    auto em=it.first;
                    if(!inRam(em,0x1700)||rds16(r,em+0x54a)<=0)continue;
                    auto pos=rd32(r,em+0xf0),pl=i?two:one,q=rd32(r,pl+0xf0);
                    if(!inRam(pos,16))continue;
                    if(duo.ticks==50){
                        wrf(r,q,rdf(r,pos));wrf(r,q+8,rdf(r,pos+8)+1.1f);
                        std::memcpy(r+pl+0x490,r+q,16);
                    }
                    if(std::getenv("GHR_TEST_JOIN") && i==0){
                        auto other=rd32(r,two+0xf0);
                        if(duo.ticks==50){
                            std::memcpy(r+other,r+q,16);
                            wrf(r,other+8,rdf(r,pos+8)-1.25f);
                            wrf(r,two+0x104,0);
                            std::memcpy(r+two+0x490,r+other,16);
                        }
                    }
                    if(duo.ticks>=60 && !ghview::finishing(rd32(r,pl+0x2f4)) && (!std::getenv("GHR_TEST_REVERSE_JOIN") || !ghview::finishing(rd32(r,two+0x2f4))))
                        {
                            if(std::getenv("GHR_TEST_STOMP") && std::getenv("KAMITE_HEADLESS")){
                                if(duo.ticks<90)queueCall(cpu,0x1f7858,{0x568288,10,4,0,0x2dbca0,em,0});
                            }else queueCall(cpu,0x1f7858,{0x568288,10,0x12,0,0x2dd270,em,0});
                        }
                    if(std::getenv("GHR_TEST_JOIN") || ++i==2)break;
                }
                if(!std::getenv("GHR_TEST_REVERSE_JOIN") && (duo.ticks==85 || duo.ticks==97))wr32(r,padBase+0x1a4,rd32(r,padBase+0x1a4)|8u);
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_REVERSE_JOIN") && (duo.ticks==250 || duo.ticks==258))
                wr32(r,padBase+0x1a4,rd32(r,padBase+0x1a4)|8u);
            if(duo.ticks==70 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_STREET") && std::getenv("GHR_TEST_STUN"))
                wr16(r,two+0x54a,43);
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_TWO_WHEELS")){
                localmenu::testWheelTick.store(duo.ticks);
                if(std::getenv("GHR_TEST_WHEEL_BEHIND")){
                    auto t=duo.ticks;
                    localmenu::naturalPads[1]=(t>=81 && t<91)?0x80800800u:0;
                }
                if(duo.ticks==48){
                    unsigned i=0;
                    for(auto &it:targets){
                        auto em=it.first;
                        if(!inRam(em,0x1700)||rds16(r,em+0x54a)<=0)continue;
                        auto pos=rd32(r,em+0xf0),pl=i?two:one,q=rd32(r,pl+0xf0);
                        if(!inRam(pos,16))continue;
                        wrf(r,q,rdf(r,pos));wrf(r,q+8,rdf(r,pos+8)+3.f);wrf(r,pl+0x104,std::getenv("GHR_TEST_WHEEL_BEHIND")?0.f:3.14159f);
                        std::memcpy(r+pl+0x490,r+q,16);
                        if(++i==2)break;
                    }
                }
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_PANEL") && room==0x100 && duo.ticks==80){
                auto q=rd32(r,two+0xf0);
                wrf(r,q,2.6f);wrf(r,q+4,.55f);wrf(r,q+8,-78.48f);wrf(r,two+0x104,3.14159f);
                std::memcpy(r+two+0x490,r+q,16);
            }
            if(duo.ticks==65 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_RANK")){
                companion.pool.rank[0]=0x34;companion.pool.rank[1]=8;KM_INFO(Game,"TEST rank 2100");
            }
            if(duo.ticks==3 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_ITEM"))
                queueCall(cpu,0x2923e8,{0x5864f0,rd32(r,two+0xf0),0x3da,0});
            // Test the original Pummel callback against a controlled close-range opponent.
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_STUN") && duo.ticks>=55 && duo.ticks<106){
                for(auto &it:targets){
                    auto em=it.first,pos=rd32(r,em+0xf0),q=rd32(r,two+0xf0);
                    if(!inRam(pos,16)||it.second.target!=two || std::abs(rdf(r,pos)-rdf(r,q))>4.f || std::abs(rdf(r,pos+8)-rdf(r,q+8))>5.f)continue;
                    if(duo.ticks==55){
                        wrf(r,q,rdf(r,pos));wrf(r,q+8,rdf(r,pos+8)+1.25f);
                        std::memcpy(r+two+0x490,r+q,16);
                    }
                    queueCall(cpu,0x1f7858,{0x568288,10,0x12,0,0x2dd270,em,0});
                    break;
                }
            }
            if(++duo.age%30==0 && std::getenv("GHR_DUO_TEST")){
                for(auto obj:{one,two}){
                    auto pos=rd32(r,obj+0xf0);
                    KM_INFO(Game,"DUO "<<(obj==one?1:2)<<" t="<<duo.ticks<<" x="<<rdf(r,pos)<<" y="<<rdf(r,pos+4)<<" z="<<rdf(r,pos+8)<<" hp="<<rd16(r,obj+0x54a)<<" m="<<rd32(r,obj+0x428)<<" f="<<rdf(r,obj+0x41c)<<" mode="<<std::hex<<rd32(r,obj+0x2f4)<<" flags="<<rd32(r,obj+0x15f4)<<std::dec<<" guard="<<rdf(r,obj+0x54c)<<" active="<<int(obj==one?r[0x5cb010]:companion.pool.heat[16]));
                }
            }
        }
        void geneHook(uint8_t *r,R5900Context *cpu,PS2Runtime *runtime){
            auto two=duo.two;
            const auto self=GPR_U32(cpu,4);
            if(retiredPartner && cpu->pc==geneTick && self!=dyingActor &&
               (self==rd32(r,genePtr) ? (dyingActor || (rd32(r,0x747a24)&8u)) : self==retiredPartner)){
                // Only the dying fighter advances. Do not let the other
                // controller keep playing or initiate a second death.
                SET_GPR_U32(cpu,2,0);cpu->pc=GPR_U32(cpu,31);return;
            }
            if(two && cpu->pc==geneTick && self==two && pairReady(r) && (ghview::cannonGame || r[duo.one+0x2f4]==6 || (rd32(r,0x747a84)&0x20000000u))){
                ghcoop::inputs.consume();
                SET_GPR_U32(cpu,2,0);cpu->pc=GPR_U32(cpu,31);return;
            }
            if(two && cpu->pc==geneTick && (self==duo.one||self==two) &&
               (ghview::paused[self==two] || ((duo.joint.enemy || duo.boss.enemy) && ghview::paused[self!=two])) && pairReady(r)){
                if(self==two){
                    ++duo.ticks;duo.previous=duo.reelPress=duo.axis=0;duo.raw=0x80808080;
                    std::memset(duo.keys,0,sizeof duo.keys);
                    ghcoop::inputs.consume();
                }
                SET_GPR_U32(cpu,2,0);cpu->pc=GPR_U32(cpu,31);return;
            }
            // Jump setup and self-issued offers read the manager before actionPass.
            FreeActor freeInput(r,self==two,0,cpu->pc==geneTick && (self==two||self==duo.one) && pairReady(r));
            if(cpu->pc==geneTick && pairReady(r) && (self==duo.one||self==two)){
                // Clear stale HUD state before this input can reopen the wheel.
                WheelScope ownWheel(r,self==two);
                if(r[self+0x2f4]==1)clearInterruptedWheel(r,self==two);
            }
            // Clear a stray mode before drain, and orphaned power after
            // depletion. Leave the native activation and release animations alone.
            if(cpu->pc==geneTick && pairReady(r) && companion.ready && (self==duo.one||self==two)
                && !ghview::script(rd32(r,0x747a84)) && !rd16(r,self+0x2f4)){
                HeatScope owner(r,self==two);
                auto flags=rd32(r,self+0x15f4);
                if((flags&0x30u)==0x20u && r[0x5cb010])r[0x5cb010]=0;
                if((flags&0x10u) && !r[0x5cb010] && rdf(r,0x5cb004)<=0.f)
                    wr32(r,self+0x15f4,(flags&~0x10u)|0x20u);
            }
            if(cpu->pc==geneTick && pairReady(r) && (self==duo.one||self==two))rememberBoss(r,self);
            JointMotion motion(r,cpu->pc==geneTick?self:0);
            if(!two||cpu->pc!=geneTick||GPR_U32(cpu,4)!=two||!isGene(r,two))return origGene(r,cpu,runtime);
            ++duo.ticks;
            auto input=ghcoop::inputs.consume();
            auto pad=input.pads[1];
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_STREET")){
                pad.connected=true;
                if(!std::getenv("GHR_TEST_STUN") && duo.ticks>80 && duo.ticks%10<3)pad.buttons|=0x8000;
                if(duo.ticks>90 && duo.ticks%13==1)pad.buttons|=0x2000;
                if(duo.ticks>=160 && duo.ticks<172)pad.buttons|=0x200;
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_BOTH")){
                pad.connected=true;
                if(duo.ticks==88 && std::getenv("GHR_TEST_STOMP") && std::getenv("KAMITE_HEADLESS"))pad.buttons|=0x2000;
                if(duo.ticks>(std::getenv("GHR_TEST_JOIN") && !std::getenv("GHR_TEST_REVERSE_JOIN")?135u:85u) && duo.ticks%8==0)pad.buttons|=0x2000;
            }
            if(std::getenv("GHR_TEST_R1")){
                pad.connected=true;
                if(duo.ticks>=70 && duo.ticks<80)pad.buttons|=0x800;
                auto confirm=std::getenv("GHR_TEST_SYNC")?185u:222u;
                if(duo.ticks>=confirm && duo.ticks<confirm+10)pad.buttons|=0x4000;
            }
            if(std::getenv("GHR_TEST_R2") && duo.ticks>=90 && duo.ticks<100){
                pad.connected=true;pad.buttons|=0x200;
            }
            if((std::getenv("GHR_TEST_GUIDE") && duo.ticks<110) || std::getenv("GHR_TEST_STUN") || std::getenv("GHR_TEST_ITEM")){
                pad.connected=true;
                if(duo.ticks>100 && duo.ticks%8==1)pad.buttons|=0x2000;
            }
            if(std::getenv("GHR_DUO_TEST") && std::getenv("KAMITE_HEADLESS") &&
               ((std::getenv("GHR_TEST_PANEL") && duo.ticks==105) ||
               (std::getenv("GHR_TEST_STONE") && duo.room==0x608 && duo.ticks==112))){
                pad.connected=true;pad.buttons|=0x2000;
            }
            if(std::getenv("GHR_TEST_ACTION")){
                pad.connected=true;
                if(duo.ticks%12==1)pad.buttons|=0x2000;
                if(duo.ticks%26==4)pad.buttons|=0x8000;
                if(duo.ticks%120<34)pad.leftY=0;
            }
            if(std::getenv("GHR_TEST_SPIN") && duo.prompt==1 && (rd32(r,two+0x2f4)&255)==1){
                pad.connected=true;
                int q=(duo.ticks/3)%4;
                (q%2?pad.leftY:pad.leftX)=q<2?255:0;
            }
            if(std::getenv("GHR_TEST_DODGE")){
                pad.connected=true;
                int q=(duo.ticks/55)%4;
                if(duo.ticks%55<10)(q<2?pad.rightX:pad.rightY)=q%2?255:0;
            }
            if(std::getenv("GHR_DUO_ACTIONS")){
                if(duo.ticks>45&&duo.ticks<75)pad.leftY=0;
                if(duo.ticks%90==10)pad.buttons|=0x8000;

            }
            const auto save=rd32(r,0x569b70);
            const auto hp=inRam(save,0x88)?rd32(r,save+0x84):0;
            Meters main;
            bool separate=companion.ready && inRam(save,0xb0);
            ReelRead choices(r,separate);
            localmenu::Scope deck(r,separate);
            // Nested hits must see the live owner, including during P2's update.
            // Keep P1 in the alternate bank until all hit callbacks have returned.
            HeatScope actorHeat(r,separate);
            if(separate){main.readStats(r,save);companion.pool.writeStats(r,save);}
            // The game packs the button bytes in reverse order. Reserve menu controls for P1.
            auto swapButtons=[](uint32_t v){return ((v>>8)|((v&0xff)<<8))&0xf0ffu;};
            if(!pad.connected || ((rd32(r,0x747a78)&0xc2000000u) && !selecting(r,two))) {pad={};input.pressed[1]=0;}
            auto buttons=swapButtons(pad.buttons|input.pressed[1]);
            // Correct both sticks only on pad 2, including the raw pressure path.
            auto reverse=[](uint8_t& v){if(v!=128)v=uint8_t(255-v);};
            reverse(pad.leftX);reverse(pad.leftY);reverse(pad.rightX);reverse(pad.rightY);
            auto stick=[&](int shift,int x,int y){
                x=127-x;y-=128;
                if(std::abs(x)<64 && std::abs(y)<64)x=y=0;
                auto dirs=(x>80?8u:x< -80?4u:0u)|(y>80?1u:y< -80?2u:0u);
                buttons|=dirs<<shift;
                return uint32_t(uint8_t(x))|(uint32_t(uint8_t(y))<<8);
            };
            duo.axis=stick(20,pad.leftX,pad.leftY);
            duo.axis|=stick(16,pad.rightX,pad.rightY)<<16;
            duo.raw=pad.rightX|(uint32_t(pad.rightY)<<8)|(uint32_t(pad.leftX)<<16)|(uint32_t(pad.leftY)<<24);
            duo.keys[0]=buttons;duo.keys[1]=duo.previous;
            duo.keys[2]=buttons&~duo.previous;
            // The wheel HUD may update on a different field from Gene. Preserve
            // a fresh edge only until that wheel consumes it, never across casts.
            if(selecting(r,two))duo.reelPress|=duo.keys[2];
            else duo.reelPress=0;
            duo.keys[3]=duo.previous&~buttons;duo.previous=buttons;
            PadScope scope(r);
            if(inRam(save,0x88))wr32(r,save+0x84,rd16(r,two+0x54a));
            auto restore=[&]{
                if(separate){
                    companion.pool.readStats(r,save);
                    if(std::getenv("GHR_DUO_TEST") && duo.ticks%60==0){
                        float h1;std::memcpy(&h1,companion.pool.heat+4,4);
                        KM_INFO(Game,"METERS tick="<<duo.ticks<<" heat="<<h1<<","<<rdf(r,0x5cb004)<<" orbs="<<int(main.orbs[0]+main.orbs[1]+main.orbs[2])<<","<<int(companion.pool.orbs[0]+companion.pool.orbs[1]+companion.pool.orbs[2]));
                    }
                    main.writeStats(r,save);
                }

                if(inRam(save,0x88))wr32(r,save+0x84,hp);

            };
            WheelScope bank(r,true);
            try{origGene(r,cpu,runtime);}catch(...){restore();throw;}
            restore();
        }
