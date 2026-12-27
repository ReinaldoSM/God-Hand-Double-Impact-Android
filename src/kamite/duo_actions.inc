// Morebs 2026-12-25 | Double Impact co-op maintenance | GPL-3.0
// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
        // cActionButton keeps one priority list. Route the selected entry and its
        // callback to the same player, including the logical pad used by B.
        bool pairReady(const uint8_t* r){
            return duo.two && isGene(r,duo.one) && isGene(r,duo.two);
        }
        unsigned nearestSide(const uint8_t* r,uint32_t obj){
            if(ghview::cannonGame||!pairReady(r)||!inRam(obj,0x100))return 0;
            if(ghview::paused[0]!=ghview::paused[1])return ghview::paused[0]?1:0;
            if(rd32(r,duo.one+0x694)==obj && ghview::finishing(rd32(r,duo.one+0x2f4)))return 0;
            if(rd32(r,duo.two+0x694)==obj && ghview::finishing(rd32(r,duo.two+0x2f4)))return 1;
            if(obj==duo.two)return 1;
            if(obj==duo.one)return 0;
            auto pos=rd32(r,obj+0xf0);
            if(!pos || !inRam(pos,12))return 0;
            for(auto who:{duo.one,duo.two}){
                auto at=rd32(r,who+0xf0);
                if(!at || !inRam(at,12))return unsigned(rd32(r,genePtr)==duo.two);
            }
            auto d=[&](uint32_t a){
                uint32_t q=rd32(r,a+0xf0);
                float x=rdf(r,q)-rdf(r,pos),z=rdf(r,q+8)-rdf(r,pos+8);
                return x*x+z*z;
            };
            return rds16(r,duo.two+0x54a)>0 && (rds16(r,duo.one+0x54a)<=0 || d(duo.two)<d(duo.one));
        }
        struct PadScope {
            uint8_t *r;
            uint32_t old[4],axis,raw,device,cmd[2],player,local;
            explicit PadScope(uint8_t *ram):r(ram){
                player=rd32(r,genePtr);axis=rd32(r,padBase+0x1f0);raw=rd32(r,padBase+0x60);
                local=rd32(r,padBase+0x70);device=rd32(r,0x5e8244);
                std::memcpy(old,r+padBase,16);std::memcpy(cmd,r+padBase+0x1a0,8);
                wr32(r,genePtr,duo.two);std::memcpy(r+padBase,duo.keys,16);
                wr32(r,padBase+0x1f0,duo.axis);wr32(r,padBase+0x70,duo.axis);
                wr32(r,padBase+0x60,duo.raw);wr32(r,0x5e8244,~duo.raw);
                auto e=duo.keys[2];
                wr32(r,padBase+0x1a0,0);
                wr32(r,padBase+0x1a4,((e&0x80)?1:0)|((e&0x40)?2:0)|((e&0x10)?4:0)|((e&0x20)?8:0)|((e&8)?0x100:0));
            }
            ~PadScope(){
                wr32(r,genePtr,player);std::memcpy(r+padBase,old,16);
                wr32(r,padBase+0x1f0,axis);wr32(r,padBase+0x60,raw);
                wr32(r,padBase+0x70,local);wr32(r,0x5e8244,device);
                std::memcpy(r+padBase+0x1a0,cmd,8);
            }
        };
        GuestFunction doorPlace=nullptr;
        void placePair(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            // Only cDoor's intra-room jump. Room loads spawn their own actors.
            if(c->pc!=0x2c4440 || GPR_U32(c,31)!=0x2001d8 || !pairReady(r) ||
               GPR_U32(c,5)!=duo.one || rd16(r,0x583ed4)!=0xffff)return doorPlace(r,c,rt);
            auto cpu=*c;
            doorPlace(r,c,rt);
            if(c->pc!=0x2001d8)return;
            PadScope pad(r);
            SET_GPR_U32((&cpu),5,duo.two);
            doorPlace(r,&cpu,rt);
            duo.localDoor=true;
            KM_INFO(Game,"Local door paired "<<std::hex<<duo.room<<" pc="<<cpu.pc);
        }
        // Merge spatial probes before cSceAt updates its single occupancy
        // history. Only manual interactions transfer control of the prompt.
        GuestFunction areaProbe=nullptr;
        uint32_t secondArea=0;
        GuestFunction panelCheck=nullptr;
        void panelEligible(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            if(c->pc!=0x2c1cc8 || GPR_U32(c,31)!=0x2c18f0 || !secondArea ||
               GPR_U32(c,5)!=secondArea || !pairReady(r))return panelCheck(r,c,rt);
            PadScope pad(r);
            panelCheck(r,c,rt);
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%15==0)
                KM_INFO(Game,"P2 manual eligible="<<GPR_U32(c,2)<<" area="<<std::hex<<secondArea);
        }
        void panelProbe(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(c->pc!=0x2c1ae0 || GPR_U32(c,31)!=0x2c17cc || !pairReady(r))
                return areaProbe(r,c,rt);
            secondArea=0;
            const auto e=GPR_U32(c,5),forward=GPR_U32(c,6),center=GPR_U32(c,7);
            if(!inRam(e,0x68)||ghview::cannonGame||ghview::paused[1]||
               !inRam(forward,16)||!inRam(center,16)||center!=forward+16||
               ghview::script(rd32(r,0x747a84)))return areaProbe(r,c,rt);
            if(duo.ticks==90 && std::getenv("GHR_DUO_TEST"))
                KM_INFO(Game,"Manual volume "<<std::hex<<e<<" type="<<int(r[e+0x38])<<" callback="<<rd32(r,e+0x5c)<<" coords="<<rdf(r,e+16)<<","<<rdf(r,e+20)<<","<<rdf(r,e+24)<<","<<rdf(r,e+28)<<","<<rdf(r,e+32));
            auto cpu=*c;
            areaProbe(r,c,rt);
            if(duo.room==0x608 && duo.ticks==90 && std::getenv("GHR_DUO_TEST"))
                KM_INFO(Game,"Event data "<<std::hex<<e<<" cb="<<rd32(r,e+0x3c)<<" arg="<<rd32(r,e+0x40));
            if(duo.room==0x608 && duo.ticks>=110 && duo.ticks<=115 && rd32(r,e+0x3c)==0x79a030 &&
               rd32(r,e+0x40)==0 && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_STONE") &&
               std::getenv("GHR_DUO_TEST")){
                secondArea=e;SET_GPR_U32(c,2,1);return;
            }
            // Merge occupancy before the game computes enter/leave edges.
            // Automatic events run once on the shared scenario, never as P2 prompts.
            const bool manual=(r[e+0x3b]&8)!=0;
            if(!manual && (duo.room<0x100 || duo.room>0x806 ||
                duo.room!=rd16(r,0x747a50) || GPR_U32(c,2)))return;
            // Both in range: allow P2 to claim the interaction with B.
            // On a simultaneous press P1 retains the original offer.
            if(c->pc!=0x2c17cc || (GPR_U32(c,2) && !ghview::paused[0] &&
               !ghview::finishing(rd32(r,duo.one+0x2f4)) && (!(duo.keys[2]&32) || (rd32(r,padBase+0x1a4)&8))))return;
            const auto p=rd32(r,duo.two+0xf0);
            struct Restore {
                uint8_t *v;uint8_t data[32];
                ~Restore(){std::memcpy(v,data,32);}
            } saved{r+forward};
            std::memcpy(saved.data,r+forward,32);
            if(!p || !inRam(p,12) || rds16(r,duo.two+0x54a)<=0)return;
            auto yaw=rdf(r,duo.two+0x104);
            for(unsigned i=0;i<3;i++){
                float origin=rdf(r,p+i*4)+(i==1?0.4f:0.f);
                wrf(r,center+i*4,origin);
                wrf(r,forward+i*4,origin+(i==0?std::sin(yaw):i==2?std::cos(yaw):0.f));
            }
            if(!manual){
                areaProbe(r,&cpu,rt);
                if(cpu.pc==0x2c17cc && GPR_U32((&cpu),2)==1){
                    SET_GPR_U32(c,2,1);
                    if(!(rd32(r,e+0x50)&0x40000000u) && rd32(r,e+0x3c)){
                        duo.areaTick=duo.ticks;
                        duo.areaPlayer=duo.two;
                    }
                    if(std::getenv("GHR_DUO_TEST") && !(rd32(r,e+0x50)&0x40000000u))
                        KM_INFO(Game,"P2 area room="<<std::hex<<duo.room<<" node="<<e<<" type="<<unsigned(r[e+0x35])<<" callback="<<rd32(r,e+0x3c));
                }
                return;
            }
            PadScope pad(r);
            areaProbe(r,&cpu,rt);
            if(duo.ticks==90 && std::getenv("GHR_DUO_TEST"))
                KM_INFO(Game,"Manual result "<<std::hex<<cpu.pc<<" ok="<<GPR_U32((&cpu),2)<<" front="<<rdf(r,forward)<<","<<rdf(r,forward+4)<<","<<rdf(r,forward+8));
            if(cpu.pc==0x2c17cc && GPR_U32((&cpu),2)==1){
                secondArea=e;SET_GPR_U32(c,2,1);
                if(std::getenv("GHR_DUO_TEST") && duo.ticks%15==0)
                    KM_INFO(Game,"P2 manual in range "<<std::hex<<e);
            }
        }
        GuestFunction actionTick=nullptr,showAction=nullptr,offer=nullptr,filterMain=nullptr;
        std::map<uint32_t,GuestFunction> objectMoves;
        // Native cSceAt door callback. The scenario has already checked
        // P1 against the entrance. Require a nearby, active partner too.
        constexpr uint32_t exitDoor=0x2c2078;
        bool together(const uint8_t *r){
            if(ghview::paused[0]||ghview::paused[1])return false;
            auto a=duo.one,b=duo.two;
            if(rds16(r,a+0x54a)<=0||rds16(r,b+0x54a)<=0)return false;
            auto x=rd32(r,a+0xf0),y=rd32(r,b+0xf0);
            if(!x || !y || !inRam(x,12) || !inRam(y,12))return false;
            float dx=rdf(r,x)-rdf(r,y),dz=rdf(r,x+8)-rdf(r,y+8);
            return dx*dx+dz*dz<=9.f && std::abs(rdf(r,x+4)-rdf(r,y+4))<=1.5f;
        }
        bool bossMode(unsigned,unsigned);
        bool canJoin(uint8_t*,unsigned,uint32_t);
        // pl00_DiscardWeapon / pl00_DiscardThrowObj clear these references
        // on release. Do not transfer a held prop when the actors cross.
        int carrierOf(const uint8_t *r,uint32_t obj){
            if(!obj || !inRam(obj,0x100))return -1;
            auto held=[&](uint32_t who){
                return rd32(r,who+0x698)==obj || rd32(r,who+0x6a0)==obj;
            };
            bool a=held(duo.one),b=held(duo.two);
            return a==b?-1:int(b);
        }
        unsigned ownerFor(uint8_t* r,uint32_t e){
            auto obj=rd32(r,e+0x14),kind=rd32(r,e+0x20);
            // Native action type 16 produces the rotating stick. Resolve a
            // lone captive before any proximity-based ownership decision.
            if(kind==16){
                bool a=r[duo.one+0x2f4]==1,b=r[duo.two+0x2f4]==1;
                if(a!=b)return b?1:0;
            }
            if(rd32(r,e+16)==exitDoor)return (duo.keys[2]&32u)?1:0;
            if(e>=0x56838c && e<0x5685ac){
                auto slot=(e-0x56838c)/0x44;
                if(duo.panel[slot])return duo.panel[slot]-1;
            }
            if(obj && inRam(obj,0x100)){
                if(int side=carrierOf(r,obj);side>=0)return unsigned(side);
                auto side=nearestSide(r,obj);
                auto near=side?duo.two:duo.one,other=side?duo.one:duo.two;
                if(ghview::finishing(rd32(r,near+0x2f4)) && rd32(r,near+0x694)!=obj &&
                   !ghview::paused[!side] && !rd16(r,other+0x2f4) && rds16(r,other+0x54a)>0 && kind==0)
                    side=!side;
                if(rd32(r,e+24)==10 && ghview::finishing(rd32(r,(side?duo.two:duo.one)+0x2f4)) &&
                   rd32(r,(side?duo.two:duo.one)+0x694)!=obj && canJoin(r,!side,obj))side=!side;
                return side;
            }
            return kind<19 ? duo.offered[kind] : 0;
        }
        void offerPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(c->pc==0x1f7858 && pairReady(r)){
                if(GPR_U32(c,8)==exitDoor && !together(r)){
                    SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return;
                }
                auto kind=GPR_U32(c,7),obj=GPR_U32(c,9);
                if(kind<19)duo.offered[kind]=obj?nearestSide(r,obj):unsigned(rd32(r,genePtr)==duo.two);
            }
            // Up/down share priority 4 and have no object. Keep the first
            // player's live entry when the second registers the same prompt.
            const auto cb=GPR_U32(c,8);
            const bool jump=cb==0x2dca58 || cb==0x2dccd0;
            if(c->pc==0x1f7858 && jump && pairReady(r)){
                auto side=unsigned(rd32(r,genePtr)==duo.two);
                duo.jump[side]=cb;
            }
            auto ra=GPR_U32(c,31);
            auto priority=GPR_U32(c,5);
            bool scenario=ra==0x2c1924 || ra==0x2c1954;
            auto side=scenario && secondArea && GPR_U32(c,16)==secondArea?2u:1u;
            const auto personal=GPR_U32(c,9)?0u:(rd32(r,genePtr)==duo.two?2u:1u);
            offer(r,c,rt);
            if(pairReady(r) && c->pc==ra){
                auto e=priority<16?rd32(r,0x568290+16*priority):0u;
                if(e>=0x56838c && e<0x5685ac && (e-0x56838c)%0x44==0){
                    duo.panel[(e-0x56838c)/0x44]=scenario?side:personal;
                    if(scenario && side==2 && std::getenv("GHR_DUO_TEST") && duo.ticks%30==0)
                        KM_INFO(Game,"P2 scenario action "<<std::hex<<rd32(r,e+16));
                }
            }
        }
        void showPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto e=GPR_U32(c,5);
            if(c->pc==0x1f7680 && pairReady(r)&&inRam(e,0x30)){
                duo.prompt=rd32(r,e+16)==exitDoor?2:ownerFor(r,e);
                if(rd32(r,e+16)==0x1bf7d8)duo.guideOwner=duo.prompt;
                auto kind=rd32(r,e+0x20);
                if(std::getenv("GHR_DUO_TEST") && (duo.ticks%15==0||duo.keys[2]&32))
                    KM_INFO(Game,"ACTION P"<<duo.prompt+1<<" kind="<<kind<<" cb="<<std::hex<<rd32(r,e+16)<<" obj="<<rd32(r,e+20)<<" player="<<rd32(r,genePtr)<<" cmd="<<rd32(r,padBase+0x1a4));
            }
            showAction(r,c,rt);
        }
        // The native action dispatcher owns eight entries. Keep their addresses
        // (Gene stores a direct pointer at +165C), but give each actor its own
        // wheel, choice tables and command legend at the retail HUD offsets.
        struct WheelBank {
            uint32_t hud=0,base=0;
            uint8_t data[0x4e0]{}, sprites[85*0xac]{}, options[0x118]{};
            bool swapped=false;
            void init(uint8_t *r){
                hud=rd32(r,0x3bd6e8);
                if(!inRam(hud,0x1468)){hud=0;return;}
                auto wheel=hud+0xea0;
                base=rd32(r,wheel+0x104);
                if(!base || !inRam(base,sizeof sprites)){hud=0;return;}
                for(unsigned j=0;j<5;j++){
                    auto list=wheel+0x100+j*0x50;
                    if(rd32(r,list+4)!=base+j*17*0xac || rd32(r,list+12)!=17){hud=0;return;}
                }
                std::memcpy(data,r+wheel,sizeof data);
                std::memcpy(sprites,r+base,sizeof sprites);
                std::memcpy(options,r+0x5685b0,sizeof options);
                swapped=false;
            }
            void exchange(uint8_t *r){
                auto flip=[](auto &a,uint8_t *b){
                    uint8_t temp[sizeof a];
                    std::memcpy(temp,b,sizeof a);std::memcpy(b,a,sizeof a);std::memcpy(a,temp,sizeof a);
                };
                flip(data,r+hud+0xea0);flip(sprites,r+base);flip(options,r+0x5685b0);
                swapped=!swapped;
            }
        } wheel;
        struct WheelScope {
            uint8_t *r=nullptr;
            WheelScope(uint8_t *ram,bool p2){
                if(p2 && wheel.hud && !wheel.swapped && wheel.hud==rd32(ram,0x3bd6e8) &&
                   rd32(ram,wheel.hud+0xfa4)==wheel.base){r=ram;wheel.exchange(r);}
            }
            ~WheelScope(){if(r)wheel.exchange(r);}
        };
        // cEmManage's catch and slot-wait counters are global. An unrelated
        // opponent must still be able to offer a punish to the free player.
        struct FreeActor {
            uint8_t *r=nullptr, caught=0;
            uint32_t wait=0;
            FreeActor(uint8_t *ram,bool second,uint32_t enemy=0,bool enabled=true){
                if(!enabled)return;
                auto other=second?duo.one:duo.two,me=second?duo.two:duo.one;
                if(!ghview::finishing(rd32(ram,other+0x2f4)) || ghview::finishing(rd32(ram,me+0x2f4)) ||
                   (enemy && rd32(ram,other+0x694)==enemy))return;
                r=ram;caught=r[0x586a2c];wait=rd32(r,0x586a04);
                r[0x586a2c]=0;wr32(r,0x586a04,0);
            }
            ~FreeActor(){if(r){r[0x586a2c]=std::max(r[0x586a2c],caught);wr32(r,0x586a04,std::max(wait,rd32(r,0x586a04)));}}
        };
        struct ActionMask {
            uint8_t *r;
            uint32_t hidden[8]{};
            ActionMask(uint8_t *ram,const unsigned *owners,unsigned side):r(ram){
                for(unsigned i=0;i<8;i++){
                    auto e=0x56838cu+0x44*i;
                    if(owners[i]==side || (rd32(r,e)&0x201)!=1 || rd32(r,e+12)!=1)continue;
                    hidden[i]=rd32(r,e+12);
                    wr32(r,e+12,0);
                    // Exempt from the native end-of-pass cleanup as well.
                    wr32(r,e,rd32(r,e)|0x200u);
                }
            }
            ~ActionMask(){
                for(unsigned i=0;i<8;i++)if(hidden[i]){
                    auto e=0x56838cu+0x44*i;
                    wr32(r,e+12,hidden[i]);wr32(r,e,rd32(r,e)&~0x200u);
                }
            }
        };
        struct Legend {uint8_t kind=0;uint32_t text=0;bool visible=false;uint32_t x=0,y=0;} legend[2];
        bool canJoin(uint8_t *r,unsigned side,uint32_t em){
            auto pl=side?duo.two:duo.one;
            if(!inRam(em,0x695)||!em || rds16(r,em+0x54a)<=0 || ghview::paused[side] ||
               rds16(r,pl+0x54a)<=0 || rd16(r,pl+0x2f4)!=0 || rd32(r,pl+0x698))return false;
            auto p=rd32(r,pl+0xf0),q=rd32(r,em+0xf0);
            // Angra's root is far beyond the playable ledge. Only while
            // the partner owns the native grab, use their contact point.
            auto lead=side?duo.one:duo.two;
            auto &entry=duo.entry[!side];
            if(entry.lead==lead && entry.enemy==em && bossMode(rd32(r,em+0x564),rd16(r,lead+0x2f4)) &&
               rd32(r,lead+0x694)==em && r[lead+0x2f6]<4 && !ghview::paused[!side] &&
               rds16(r,lead+0x54a)>0 && p && inRam(p,16) && std::abs(rdf(r,p+4)-entry.y)<1.2f &&
               std::hypot(rdf(r,p)-entry.x,rdf(r,p+8)-entry.z)<2.25f)return true;
            if(duo.room==0x801 && rd32(r,em+0x564)==0x26a &&
               rd16(r,lead+0x2f4)==0x4200 && rd32(r,lead+0x694)==em &&
               r[lead+0x2f6]<4 && !ghview::paused[!side] && rds16(r,lead+0x54a)>0)
                q=rd32(r,lead+0xf0);
            return p && inRam(p,16) && q && inRam(q,16) && std::abs(rdf(r,p+4)-rdf(r,q+4))<1.2f &&
                   std::hypot(rdf(r,p)-rdf(r,q),rdf(r,p+8)-rdf(r,q+8))<2.25f;
        }
        // cEm00_GetPlMotion 4f..51. Use only the attacker's motions from
        // em6a, never its paired enemy controller, camera or event flags.
        constexpr unsigned jointOff[]={0,7104,7296,15488,15808,32064,32256};
        constexpr unsigned loopSeq=jointOff[6],jointBytes=loopSeq+384;
        constexpr unsigned jointSlot(unsigned index){return index==3?loopSeq:jointOff[index];}
        uint32_t jointBank(uint8_t *r,bool kicks){
            static uint32_t banks[2]{};
            auto &base=banks[kicks];
            const unsigned tag=0x504d4c34+unsigned(kicks);
            if(base && rd32(r,base-12)==tag && xram_heap::blockRoom(r,base)>=jointBytes)return base;
            auto file=disc_files::open()?disc_files::find("em/em6a.dat"):std::nullopt;
            std::vector<uint8_t> dat;
            if(!file || !disc_files::read(*file,dat) || dat.size()!=1492672 || rd32(dat.data(),0)!=3998)return 0;
            const unsigned first=unsigned(dat.size())-jointOff[6];
            for(unsigned i=0;i<6;i++){
                unsigned pos=first+jointOff[i];
                if(rd32(dat.data(),4+4*(3992+i))!=pos ||
                   rd32(dat.data(),pos)!=(i%2?0x00514553u:0x3362746du))return 0;
            }
            base=xram_heap::alloc(r,jointBytes,128,tag);
            if(!base)return 0;
            std::memcpy(r+base,dat.data()+first,jointOff[6]);
            // Gene's native kick chain, entries 511..516. Keep the original
            // player DAT immutable, including when both players use one skin.
            if(kicks){
                const auto &pack=duoskin::packs[0][0];
                bool valid=pack.size()>4*519;
                for(unsigned i=0;valid && i<6;i++){
                    unsigned pos=rd32(pack.data(),4*(512+i)),end=rd32(pack.data(),4*(513+i));
                    valid=pos<end && end<=pack.size() && end-pos<=jointOff[i+1]-jointOff[i] &&
                          end-pos>=64 && rd32(pack.data(),pos)==(i%2?0x00514553u:0x3362746du);
                    if(valid)std::memcpy(r+base+jointOff[i],pack.data()+pos,end-pos);
                }
                if(!valid){xram_heap::free(r,base);base=0;return 0;}
            }
            // Angra's loop SEQ has no room for a full hit list after its
            // sound cues. Bind a private, expanded copy for both actors.
            std::memcpy(r+base+loopSeq,r+base+jointOff[3],jointOff[4]-jointOff[3]);
            for(unsigned i=0;i<3;i++){
                // Bone 255 is locomotion. Angra's exit translates over 13 m.
                // Let the stage collision and formation own horizontal movement.
                const unsigned mot=base+jointOff[i*2];
                for(unsigned k=0;k<r[mot+6];k++){
                    auto rec=mot+8+12*k;
                    if(r[rec]==255 && (r[rec+1]==0x10 || r[rec+1]==0x12)){
                        r[rec+1]&=15;wr16(r,rec+2,0);wr32(r,rec+8,0);
                    }
                }
                unsigned seq=base+jointSlot(2*i+1),at=seq+rd16(r,seq+16);
                wr16(r,seq+22,0);
                // Use Gene's kick contacts verbatim, excluding root and
                // control flags. Punch contacts follow Angra's sound keys.
                unsigned count=0;
                auto hit=[&](unsigned start,unsigned end,unsigned type){
                    unsigned dst=at+8*count++;
                    wr16(r,dst,start);wr16(r,dst+2,end);wr32(r,dst+4,type);
                };
                if(kicks){
                    const auto n=rd16(r,seq+18);
                    for(unsigned t=0;t<n;t++){
                        unsigned row=at+8*t,type=rd32(r,row+4);
                        if(type==1 || type==2)hit(rd16(r,row),rd16(r,row+2),type);
                    }
                }else if(i==0)hit(45,48,1);
                else if(i==1){
                    for(unsigned f:{3u,10u,18u,27u,36u,43u,53u})hit(f,f+2,1);
                }else hit(67,73,2);
                wr16(r,seq+18,count);
                wr16(r,seq+20,at+8*count-seq);
            }
            return base;
        }
        // The two DATs may be shared. Restore both random variants as soon
        // as this actor has bound its animation, including on guest exits.
        bool pinned(uint8_t *r){
            const auto &j=duo.joint;
            return j.enemy && !j.impact && j.pos && inRam(j.pos,16) && rd32(r,j.enemy+0xf0)==j.pos &&
              rd32(r,j.enemy+0x540)==j.model && rds16(r,j.enemy+0x54a)>0 &&
              rd16(r,duo.one+0x2f4)==0x3800 && rd16(r,duo.two+0x2f4)==0x3800 &&
              rd32(r,duo.one+0x694)==j.enemy && rd32(r,duo.two+0x694)==j.enemy;
        }
        void placeJoint(uint8_t *r,unsigned actor){
            auto &j=duo.joint;
            auto p=rd32(r,actor+0xf0);
            if(!p || !inRam(p,16))return;
            const bool victim=actor==j.enemy;
            float depth=victim?0.f:(j.kicks?.92f:.77f);
            float offset=victim?0.f:(actor==j.lead?1.f:-1.f)*(j.kicks?.40f:.36f);
            float dx=depth*j.x+offset*j.z,dz=depth*j.z-offset*j.x;
            wrf(r,p,j.anchorX+dx);wrf(r,p+8,j.anchorZ+dz);
            wrf(r,actor+0x104,victim?std::atan2(j.x,j.z):std::atan2(-dx,-dz));
            if(!victim){
                wrf(r,actor+0x490,j.anchorX+dx);wrf(r,actor+0x498,j.anchorZ+dz);
            }
        }
        struct JointMotion {
            uint8_t *r;uint32_t dat=0,old[12]{},actor=0;
            JointMotion(uint8_t *ram,uint32_t a):r(ram){
                auto &j=duo.joint;
                if(!j.enemy || !a || (a!=duo.one && a!=duo.two) || rd16(r,a+0x2f4)!=0x3800 ||
                   rd32(r,a+0x694)!=j.enemy)return;
                actor=a;if(pinned(r))placeJoint(r,a);
                dat=rd32(r,a+0x304);
                for(unsigned i=0;i<12;i++){
                    unsigned slot=dat+(i<6?0x69c:0x800)+4*(i%6);
                    old[i]=rd32(r,slot);wr32(r,slot,j.bank+jointSlot(i%6)-dat);
                }
            }
            ~JointMotion(){
                if(actor && pinned(r))placeJoint(r,actor);
                if(dat)for(unsigned i=0;i<12;i++)wr32(r,dat+(i<6?0x69c:0x800)+4*(i%6),old[i]);
            }
        };
        void updateJoint(uint8_t *r){
            ghview::jointTarget=0;
            auto &j=duo.joint;
            if(!j.enemy)return;
            const unsigned a=duo.one,b=duo.two;
            if(!pairReady(r)||rd16(r,0x747a50)!=duo.room||rd32(r,genePtr)!=a||
               ghview::script(rd32(r,0x747a84))||duo.ticks-j.start>980||
               rd16(r,a+0x2f4)!=0x3800||rd16(r,b+0x2f4)!=0x3800||
               rd32(r,a+0x694)!=j.enemy||rd32(r,b+0x694)!=j.enemy||
               rds16(r,a+0x54a)<=0||rds16(r,b+0x54a)<=0){
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Joint end t="<<duo.ticks<<" modes="<<std::hex<<rd32(r,a+0x2f4)<<","<<rd32(r,b+0x2f4));
                j={};return;
            }
            if(ghview::paused[0]||ghview::paused[1]){++j.start;return;}
            auto q=rd32(r,j.enemy+0xf0);
            if(!q || q!=j.pos || !inRam(q,16) || rd32(r,j.enemy+0x540)!=j.model){j={};return;}
            ghview::jointTarget=j.enemy;
            ghview::formationX=j.x;ghview::formationZ=j.z;
            ghview::flight=0;
            if(j.impact){
                float dx=rdf(r,q)-j.hitX,dz=rdf(r,q+8)-j.hitZ;
                ghview::flight=std::clamp(-dx*j.x-dz*j.z,0.f,8.f);
                unsigned since=duo.ticks-j.impact;
                if(std::getenv("GHR_DUO_TEST") && (since<6 || since%10==0))
                    KM_INFO(Game,"Launch +"<<since<<" state="<<std::hex<<rd32(r,j.enemy+0x2f4)<<std::dec<<" travel="<<(-dx*j.x-dz*j.z)<<" lateral="<<dx*j.z-dz*j.x<<" speed="<<rdf(r,j.enemy+0x5c8)<<" yaw="<<rdf(r,j.enemy+0x104));
                // Only steer the native airborne reaction. The game retains
                // ownership of wall impacts, landing, recovery and death.
                if(rd16(r,j.enemy+0x2f4)==0x401 && r[j.enemy+0x2f6]==1 && since<=24){
                    float v=rdf(r,j.enemy+0x5c8);
                    if(std::abs(v)>.01f && std::abs(v)<2.f){
                        float dir=v<0?1.f:-1.f;
                        wrf(r,j.enemy+0x104,std::atan2(dir*j.x,dir*j.z));
                        if(since==1)wrf(r,j.enemy+0x5c8,std::copysign(std::min(1.8f,std::abs(v)*1.25f),v));
                    }
                }
            }
            unsigned phase=r[a+0x2f6];
            if(phase!=j.phase){
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Joint step "<<phase<<","<<int(r[b+0x2f6])<<" t="<<duo.ticks<<" mot="<<std::hex<<rd32(r,a+0x428)<<","<<rd32(r,b+0x428)<<" bank="<<j.bank);
                // One extra second of live mashing, once per pair.
                if(phase==3 && !j.extended){
                    j.extended=true;
                    for(auto pl:{a,b})wr16(r,pl+0x568,120);
                }
                j.phase=phase;
            }
            if(pinned(r))for(auto pl:{a,b,j.enemy})placeJoint(r,pl);
            if(phase!=r[b+0x2f6])return;
            if(phase==3){
                // Share the extended mash timer. Animation wraps at 60,
                // so taking the larger frame would pin the loop at its end.
                float frame=rdf(r,j.lead+0x41c);

                unsigned level=std::max(rd32(r,a+0x15b4),rd32(r,b+0x15b4));
                for(auto pl:{a,b}){
                    wrf(r,pl+0x41c,frame);wr32(r,pl+0x15b4,level);
                    wr16(r,pl+0x568,rd16(r,j.lead+0x568));
                }
            }
            if(j.impact || (phase>=5 && rdf(r,a+0x41c)>=(j.kicks?34.f:68.f)))return;
            if(phase==5 && std::getenv("GHR_DUO_TEST") && duo.ticks%30==0){
                auto p1=rd32(r,a+0xf0),p2=rd32(r,b+0xf0);
                KM_INFO(Game,"Joint formation kick="<<j.kicks<<" gap="<<std::hypot(rdf(r,p1)-rdf(r,p2),rdf(r,p1+8)-rdf(r,p2+8)));
            }
        }
        
        // Only the four special Pummel callbacks (message 3023) use these
        // player modes. Leave the enemy's paired state and phase changes alone.
        bool bossMode(unsigned kind,unsigned mode){
            return (kind==0x260 && mode==0x3f00) || (kind==0x264 && mode==0x4000) ||
                   (kind==0x265 && mode==0x4100) || (kind==0x26a && mode==0x4200);
        }
        // The native offer dispatcher (2dd01c) reads cEm00::emNo,
        // not the render actor ID. Never feed a boss to the street throw.
        unsigned bossCallback(unsigned kind){
            switch(kind){
                case 0x260:return 0x2dd7b0;
                case 0x264:return 0x2dd870;
                case 0x265:return 0x2dd930;
                case 0x26a:return 0x2dd9f0;
                default:return 0;
            }
        }
        void rememberBoss(uint8_t*r,unsigned pl){
            auto &slot=duo.entry[pl==duo.two];
            auto em=rd32(r,pl+0x694),pos=rd32(r,pl+0xf0);
            if(!em || !inRam(em,0x700) || !bossMode(rd32(r,em+0x564),rd16(r,pl+0x2f4)) ||
               !pos || !inRam(pos,16) || ghview::script(rd32(r,0x747a84))){slot={};return;}
            if(slot.lead!=pl || slot.enemy!=em)
                slot={pl,em,rdf(r,pos),rdf(r,pos+4),rdf(r,pos+8)};
        }
        // Only the guest turns. Keep the native grab owner's transform
        // untouched so it cannot feed a displacement back into the boss.
        void alignBossPartner(uint8_t*r,unsigned lead,unsigned guest,unsigned mode){
            auto p=rd32(r,lead+0xf0),q=rd32(r,guest+0xf0);
            if(!p||!q||p==q||!inRam(q,16)||!inRam(p,16))return;
            float yaw=rdf(r,lead+0x104),side=.62f,advance=0.f,turn=0.f;
            if(mode==0x4000 || mode==0x4100){
                // Orbit the contact point of the solo animation instead of
                // placing the partner on a parallel punching line.
                const bool mounted=mode==0x4000;
                const float reach=mounted?.65f:.77f;
                side=mounted?.42f:.46f;
                const float along=std::sqrt(reach*reach-side*side);
                advance=reach-along;
                turn=std::atan2(side,along);
            }
            const float s=std::sin(yaw),c=std::cos(yaw);
            const float x=rdf(r,p)+side*c+advance*s,z=rdf(r,p+8)-side*s+advance*c;
            wrf(r,q,x);wrf(r,q+8,z);wrf(r,guest+0x490,x);wrf(r,guest+0x498,z);
            wrf(r,q+4,rdf(r,p+4));wrf(r,guest+0x494,rdf(r,p+4));
            wrf(r,guest+0x104,yaw-turn);
        }
        void updateBossPair(uint8_t *r){
            if(pairReady(r)){rememberBoss(r,duo.one);rememberBoss(r,duo.two);}
            auto &j=duo.boss;
            if(!j.enemy)return;
            auto lead=j.lead,guest=lead==duo.one?duo.two:duo.one;
            if(!pairReady(r)||duo.room!=rd16(r,0x747a50)||ghview::script(rd32(r,0x747a84))||
               rd32(r,j.enemy+0xf0)!=j.pos ||
               !bossMode(rd32(r,j.enemy+0x564),j.mode) ||
               !inRam(j.pos,16)){
                j={};return;
            }
            auto paired=[&](unsigned a){return rd16(r,a+0x2f4)==j.mode && rd32(r,a+0x694)==j.enemy;};
            if(!paired(lead)||!paired(guest)||duo.ticks-j.start>1200u){
                // No second finisher against an already released boss. Never
                // override a hit, death, or a different action on either side.
                for(auto pl:{lead,guest})if(paired(pl) && rds16(r,pl+0x54a)>0){
                    wr32(r,pl+0x2f4,0);
                    wr32(r,pl+0x15f4,rd32(r,pl+0x15f4)&~0x80000u);
                    wr32(r,pl+0x694,0);
                }
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Boss pair exit "<<duo.ticks-j.start);
                j={};return;
            }
            if(ghview::paused[0]||ghview::paused[1]){++j.start;return;}
            unsigned phase=r[lead+0x2f6];
            if(std::getenv("GHR_DUO_TEST") && (duo.ticks-j.start<4 || duo.ticks%60==0))
                KM_INFO(Game,"Boss restart "<<duo.ticks-j.start<<" phase="<<phase<<","<<int(r[guest+0x2f6])<<" left="<<rds16(r,lead+0x568)<<","<<rds16(r,guest+0x568));
            // A step is an entry point, not an animation. Re-enter the
            // native starter if the partner missed it. Steps 4/6 have
            // different endings and must be selected by the lead only.
            auto& other=r[guest+0x2f6];
            if(phase>7 || other>7)return;
            if(phase==3 && other==3){
                auto level=std::max(rd32(r,lead+0x15b4),rd32(r,guest+0x15b4));
                wr32(r,lead+0x15b4,level);wr32(r,guest+0x15b4,level);
                wr16(r,guest+0x568,rd16(r,lead+0x568));
            }
            if(phase==2 || phase==4 || phase==6)other=uint8_t(phase);
            if(phase&1u){
                if(other!=phase || !rd32(r,guest+0x428) ||
                   rd32(r,guest+0x428)!=rd32(r,lead+0x428) ||
                   rd32(r,guest+0x42c)!=rd32(r,lead+0x42c)){
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Boss pair rebind "<<phase<<","<<int(other));
                    other=uint8_t(phase-1);
                }else{
                    for(unsigned off:{0x41cu,0x430u,0x440u,0x444u})wr32(r,guest+off,rd32(r,lead+off));
                }
            }
            if(!phase)return;
            alignBossPartner(r,lead,guest,j.mode);
        }
        void partnerAction(uint8_t *r,R5900Context *c,PS2Runtime *rt,unsigned side,unsigned enemy,unsigned mode){
            // Stomp invokes its retail B handler. Boss joins set up only the
            // partner via pl00, never run a second enemy grab callback.
            auto guest=side?duo.two:duo.one,lead=side?duo.one:duo.two;
            // The shared catch belongs to the first player. Validate the
            // boss's own MOT/SEQ pair before committing a second player.
            unsigned clip=0;
            if(mode){
                if(!enemy || !inRam(enemy,0x700) || ghview::demonElvis(duo.room,rd32(r,enemy+0x564)) ||
                   !bossMode(rd32(r,enemy+0x564),mode) ||
                   rd16(r,lead+0x2f4)!=mode || rd32(r,lead+0x694)!=enemy || r[lead+0x2f6]>=4 ||
                   rd16(r,guest+0x2f4) || duo.boss.enemy || duo.joint.enemy)return;
                // 23a300 table, matching MashMoves::pairMotion.
                constexpr unsigned first[]={0x45,0x49,0x4c,0x4f};
                constexpr unsigned table[]={0x3204,0x33f4,0x39b8,0x3e64};
                unsigned index=(mode>>8)-0x3f, loop=r[lead+0x2f6]>=2;
                unsigned pack=rd32(r,enemy+0x304),off=table[index]+8*loop;
                if(!pack || !inRam(pack,off+8) || !rt->lookupFunction(0x23a300))return;
                for(auto field:{off,off+4}){
                    unsigned rel=rd32(r,pack+field);
                    if(!rel || rel>0x2000000 || !inRam(pack+rel,16))return;
                }
                clip=first[index]+loop;
            }
            unsigned addr=mode?0x129718:0x2dbca0;
            auto fn=rt->lookupFunction(addr);
            if(!fn)return;
            auto cpu=*c;cpu.pc=addr;
            SET_GPR_U32((&cpu),4,mode?guest:enemy);
            SET_GPR_U32((&cpu),5,enemy);
            SET_GPR_U32((&cpu),6,mode?((mode>>8)-0x1c):0);
            FreeActor local(r,side);
            auto run=[&](){
                rt->eeScheduler().beginHostCall();
                try{fn(r,&cpu,rt);}catch(...){rt->eeScheduler().endHostCall();throw;}
                rt->eeScheduler().endHostCall();
            };
            if(side){PadScope pad(r);run();}else run();
            if(mode && rd16(r,guest+0x2f4)==mode && rd32(r,guest+0x694)==enemy){
                duo.boss={enemy,lead,mode,rd32(r,enemy+0xf0),duo.ticks};
                // Bind the guest immediately. Never re-run catchEnemy on
                // a second actor: it moves the boss and awards level points.
                unsigned restart=r[lead+0x2f6]>=2?2:1;
                auto p=rd32(r,lead+0xf0),q=rd32(r,guest+0xf0);
                if(p && q && inRam(p,16) && inRam(q,16)){
                    std::memcpy(r+q,r+p,12);std::memcpy(r+guest+0x490,r+p,12);
                    wrf(r,guest+0x104,rdf(r,lead+0x104));
                }
                if(mode==0x4000 || mode==0x4100)alignBossPartner(r,lead,guest,mode);
                wr16(r,guest+0x56a,rd16(r,lead+0x56a));
                auto play=[&](unsigned actor){
                    cpu=*c;cpu.pc=0x23a300;fn=rt->lookupFunction(cpu.pc);
                    SET_GPR_U32((&cpu),4,enemy);SET_GPR_U32((&cpu),5,clip);
                    cpu.f[12]=cpu.f[13]=0.0f;
                    if(actor==duo.two){PadScope pad(r);run();}else run();
                };
                play(guest);
                if(restart==1 && r[lead+0x2f6]==1)play(lead);
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Boss bound clip="<<std::hex<<clip<<" motion="<<rd32(r,guest+0x428)<<" seq="<<rd32(r,guest+0x42c));
                for(auto pl:{lead,guest}){
                    if(pl==guest || r[pl+0x2f6])r[pl+0x2f6]=uint8_t(restart);
                    wr16(r,pl+0x568,90);
                    for(unsigned off:{0x15b0u,0x15b4u,0x15b8u})wr32(r,pl+off,0);
                }
            }
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Partner action side="<<side<<" states="<<std::hex<<rd16(r,lead+0x2f4)<<","<<rd16(r,guest+0x2f4));
        }
        void joinPummel(uint8_t *r,R5900Context *c,PS2Runtime *rt,unsigned side,uint32_t enemy){
            // Phase 56 is a free-standing mash. A second paired throw would
            // instead take ownership of the enemy's skeleton from the lead.
            if(duo.joint.enemy || duo.boss.enemy || !inRam(enemy,0x700) || bossCallback(rd32(r,enemy+0x564)))return;
            auto lead=side?duo.one:duo.two,guest=side?duo.two:duo.one;
            auto p=rd32(r,lead+0xf0),q=rd32(r,enemy+0xf0);
            float x=rdf(r,p)-rdf(r,q),z=rdf(r,p+8)-rdf(r,q+8),len=std::hypot(x,z);
            if(!(len>.01f && len<3.f))return;
            bool kicks=r[lead+0x2f6] && r[lead+0x2f7]==0;
            if(std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_STYLE"))
                kicks=std::getenv("GHR_TEST_STYLE")[0]=='K';
            auto bank=jointBank(r,kicks);
            if(!bank)return;
            auto fn=rt->lookupFunction(0x2dd270);
            if(!fn)return;
            auto cpu=*c;cpu.pc=0x2dd270;
            SET_GPR_U32((&cpu),4,enemy);
            FreeActor local(r,side);
            auto call=[&](){
                rt->eeScheduler().beginHostCall();
                try{fn(r,&cpu,rt);}catch(...){rt->eeScheduler().endHostCall();throw;}
                rt->eeScheduler().endHostCall();
            };
            if(side){PadScope pad(r);call();}else call();
            if(rd16(r,guest+0x2f4)!=0x3800 || rd32(r,guest+0x640)!=enemy)return;

            duo.joint={enemy,bank,duo.ticks,x/len,z/len,lead,0,0,kicks};
            auto &j=duo.joint;
            j.pos=q;j.model=rd32(r,enemy+0x540);j.anchorX=rdf(r,q);j.anchorZ=rdf(r,q+8);
            if(ghview::chooseLane)
                ghview::chooseLane(r,rdf(r,q),rdf(r,q+4),rdf(r,q+8),duo.joint.x,duo.joint.z);
            for(auto pl:{lead,guest}){
                wr32(r,pl+0x640,enemy);wr32(r,pl+0x694,enemy);
                wr32(r,pl+0x2f4,0x3800);
                wr32(r,pl+0x15b0,0);wr32(r,pl+0x15b4,0);wr32(r,pl+0x15b8,0);
            }
            for(auto actor:{lead,guest,enemy})placeJoint(r,actor);
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Joined Pummel P"<<side+1<<" target="<<std::hex<<enemy<<" state="<<rd16(r,(side?duo.two:duo.one)+0x2f4));
        }
        // The stage scripts keep a single actor across yields. Never start
        // them on the clone: later animation and visibility restores target Gene.
        struct EventPilot {
            unsigned origin=0,remaining=0;
            bool active=false;
            void claim(unsigned room,bool second){
                if(active)return;
                origin=room;
                remaining=second && (room==0x301 || room==0x501)?600:0;
            }
            bool update(unsigned room,bool cannon,bool dead){
                bool boat=origin==0x501 && room==0x501 && cannon;
                if(dead || (room!=origin && !boat) || (active && !boat && !cannon)){
                    *this={};return false;
                }
                if(!remaining)return false;
                if(boat || (origin==0x301 && cannon))active=true;
                if(!active)--remaining;
                return active;
            }
        } pilot;
        // A room may contain both a solo cannon and a normal co-op encounter.
        // r501 CannonTask enters the soft event at 79a320, then sets done (+38c).
        uint32_t shipGame=0;
        GuestFunction softBegin=nullptr,softEnd=nullptr,openSwitch=nullptr,closeSwitch=nullptr;
        struct SwitchView {
            uint8_t* flag;uint8_t saved;
            SwitchView(uint8_t*r,unsigned obj):flag(r+obj+0x763),saved(*flag){*flag=0;}
            ~SwitchView(){*flag=saved;}
        };
        GuestFunction endSwitchView=nullptr;
        void switchViewEnd(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            const auto obj=GPR_U32(c,4);
            auto it=duo.localSwitches.find(obj);
            if(c->pc!=0x1a4cf8 || it==duo.localSwitches.end() || !inRam(obj,0x79e) ||
               duo.room!=rd16(r,0x747a50) || it->second!=rd32(r,obj+0x214))
                return endSwitchView(r,c,rt);
            SwitchView view(r,obj);
            endSwitchView(r,c,rt);
            duo.localSwitches.erase(obj);
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"P2 switch finished room="<<std::hex<<duo.room<<" open="<<int(r[obj+0x761]));
        }
        void switchPass(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            auto obj=GPR_U32(c,4);
            const bool closing=c->pc==0x1a4da8;
            auto dispatch=closing?closeSwitch:openSwitch;
            bool eligible=(closing || c->pc==0x1a4d48) && pairReady(r) && obj && inRam(obj,0x764) &&
                duo.room==rd16(r,0x747a50) && r[obj+0x761]==unsigned(closing) && r[obj+0x762]!=1 && !r[obj+0x760];
            bool second=rd32(r,genePtr)==duo.two;
            // Use the object's native no-subcamera mode for remote switches.
            // Keep both split views running. No synthetic open or story flags.
            if(eligible && second && r[obj+0x763]){
                SwitchView view(r,obj);
                dispatch(r,c,rt);
                if(r[obj+0x760])duo.localSwitches[obj]=rd32(r,obj+0x214);
            }else dispatch(r,c,rt);
            if(eligible && !closing && r[obj+0x760]){
                pilot.claim(duo.room,second);
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Switch accepted P"<<(second?2:1)<<" room="<<std::hex<<duo.room);
            }
        }
        template<bool enter> void softEvent(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            auto call=enter?softBegin:softEnd;
            if(c->pc!=(enter?0x2c39b0u:0x2c3c10u) || !pairReady(r))return call(r,c,rt);
            ghview::arrival={};
            // A short automatic event can start several ticks after its trigger.
            duo.scenePlayer=enter && duo.areaPlayer==duo.two && duo.ticks-duo.areaTick<=15 &&
                duo.room==rd16(r,0x747a50) ? duo.two : 0;
            duo.areaPlayer=0;
            // r301 79a248: event 6 spawns enemies 5 and 6. The release at
            // 79a380 immediately precedes the barrier closing at 79a38c.
            if(!enter && duo.room==0x301 && rd16(r,0x747a50)==0x301 && GPR_U32(c,31)==0x79a388){
                duo.circusReturn=true;
                KM_INFO(Game,"Circus return: pair requested");
            }
            if(enter && rd16(r,0x747a50)==0x501 && GPR_U32(c,31)==0x79a328)
                shipGame=rd32(r,0x7a09d0);
            // Freeze and release the same story actor even if the switch was
            // opened under PadScope(P2). The object still reads the original pad.
            struct Restore {
                uint8_t *r;unsigned actor;
                ~Restore(){wr32(r,genePtr,actor);}
            } restore{r,rd32(r,genePtr)};
            wr32(r,genePtr,duo.one);
            HeatScope native(r,false);
            call(r,c,rt);
        }
        bool personalJump(unsigned room,unsigned callback){
            return (room==0x608 && callback==0x79a030) ||
                   (room==0x607 && callback==0x799d68) ||
                   (room==0x600 && callback==0x79ac50);
        }
        GuestFunction nodeAction=nullptr,doorAction=nullptr;
        template<bool door> void nativeEvent(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto call=door?doorAction:nodeAction;
            const auto ra=GPR_U32(c,31);
            if(c->pc!=(door?exitDoor:0x2c2138u) || (ra!=0x1f7490 && ra!=0x1f753c) ||
               !pairReady(r) || duo.room!=rd16(r,0x747a50))return call(r,c,rt);
            auto actor=rd32(r,genePtr);
            const bool second=actor==duo.two;
            // A retained prompt may outlive its owner or the shared door range.
            if(ghview::paused[second] || rds16(r,actor+0x54a)<=0 || (door && !together(r))){
                SET_GPR_U32(c,2,0);c->pc=ra;return;
            }
            // r608's six stepping stones schedule a personal jump, not a
            // cutscene. Keep the initiating actor through the task's yield.
            auto node=GPR_U32(c,4);
            if(!door && inRam(node,0x44) && personalJump(duo.room,rd32(r,node+0x3c))){
                auto index=rd32(r,node+0x40);
                if(duo.room==0x608 && index<6)duo.stone[index]=actor;
                // r607: preserve the activator for the delayed brazier check.
                if(duo.room==0x607 && index<3)duo.brazierUser[index]=actor;
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Stone P"<<(second?2:1)<<" index="<<rd32(r,node+0x40));
                return call(r,c,rt);
            }
            if(second && (ghview::paused[0] || ghview::finishing(rd32(r,duo.one+0x2f4)) ||
               rds16(r,duo.one+0x54a)<=0 || r[duo.one+0x2f4]==1 || ghview::cannonGame)){
                SET_GPR_U32(c,2,0);c->pc=ra;return;
            }
            HeatScope native(r,false);
            {
                struct RestoreActor {
                    uint8_t *ram;uint32_t actor;
                    ~RestoreActor(){wr32(ram,genePtr,actor);}
                } restore{r,actor};
                wr32(r,genePtr,duo.one);
                call(r,c,rt);
            }
            if(c->pc==ra && GPR_U32(c,2)){
                pilot.claim(duo.room,second);
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Native event P"<<(second?2:1)<<" room="<<std::hex<<duo.room<<" door="<<door);
            }
        }
        struct ManualScope {
            ManualScope(){++duo.manualDepth;}
            ~ManualScope(){if(duo.manualDepth)--duo.manualDepth;}
        };
        // Magazine and guide tasks wait on the low command word, which PadScope
        // clears for gameplay. Preserve native P1 input and relay a fresh P2 edge.
        std::atomic<unsigned> readingSerial{0};
        void sampleReadingButtons(unsigned buttons){
            static unsigned last=0;
            if(buttons & ~last & 0x6000u)++readingSerial;
            last=buttons;
        }
        bool readingTask(unsigned cb){return cb==0x1a6af8 || cb==0x1bf8c8;}
        GuestFunction createShared=nullptr;
        GuestFunction createManual=nullptr,stepManual=nullptr;
        void rememberManual(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            const bool shared=c->pc==0x2d58e8;
            if(shared || c->pc==0x2d58b8){
                auto task=GPR_U32(c,4),cb=GPR_U32(c,5);
                duo.manual.erase(task);
                if((!shared || readingTask(cb)) && duo.manualDepth && cb && inRam(task,0x58) && pairReady(r) &&
                   rd32(r,genePtr)==duo.two && (readingTask(cb) || personalJump(duo.room,cb) || rd32(r,task)==rd32(r,0x3c2f84)+0x1c)){
                    duo.manual[task]={cb,GPR_U32(c,6),duo.two,duo.room,readingSerial.load()};
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Manual P2 task "<<std::hex<<task<<" callback="<<cb);
                }
            }
            (shared?createShared:createManual)(r,c,rt);
        }
        void resumeManual(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            auto task=GPR_U32(c,4);
            auto it=duo.manual.find(task);
            if(c->pc!=0x2d57c8 || it==duo.manual.end())return stepManual(r,c,rt);
            auto entry=it->second;
            if(!pairReady(r)||entry.room!=duo.room||entry.actor!=duo.two||
               rd32(r,task+0x14)!=entry.callback||rd32(r,task+0x18)!=entry.argument||
               !rd16(r,task+12)){
                duo.manual.erase(it);return stepManual(r,c,rt);
            }
            if(readingTask(entry.callback)){
                // No player substitution for shared camera / scene teardown.
                const auto serial=readingSerial.load();
                auto cmd=padBase+0x1a0;
                const bool confirm=serial!=entry.readSerial;
                it->second.readSerial=serial;
                // The reader wakes on its own EE thread after stepManual returns.
                // Leave the edge for that pad frame, like the native P1 poll.
                // The next input poll rebuilds the command mask.
                if(confirm && (rd32(r,0x747a84)&0x10000u))
                    wr32(r,cmd,rd32(r,cmd)|0x10000000u);
                HeatScope heat(r,entry.callback==0x1a6af8 && companion.ready);
                stepManual(r,c,rt);
                if(std::getenv("GHR_DUO_TEST") && (confirm || !rd16(r,task+12)))
                    KM_INFO(Game,"Read P2 "<<std::hex<<entry.callback<<" confirm="<<confirm<<" state="<<rd16(r,task+12));
                if(!rd16(r,task+12))duo.manual.erase(task);
                return;
            }
            ManualScope owner;
            PadScope input(r);
            HeatScope heat(r,true);
            FreeActor local(r,true);
            stepManual(r,c,rt);
            if(!rd16(r,task+12))duo.manual.erase(task);
        }
        void actionPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto hud=rd32(r,0x3bd6e8);
            if(c->pc!=0x1f7360 || !pairReady(r) || GPR_U32(c,4)!=0x568288 || !inRam(hud,0x1468))
                return actionTick(r,c,rt);
            if(ghview::cannonGame)return actionTick(r,c,rt);
            bool press[2]={bool(rd32(r,padBase+0x1a4)&8),bool(duo.keys[2]&32)};
            if(std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_BOSS_B") && std::getenv("GHR_DUO_TEST") &&
               duo.ticks>=95 && duo.ticks<250 && !duo.boss.enemy){
                unsigned side=std::getenv("GHR_TEST_SECOND_LEAD")?0:1;
                if(duo.ticks>=(std::getenv("GHR_TEST_LATE_JOIN")?185u:95u))press[side]=true;
            }
            // Execute independent retail jumps only on a fresh, local offer.
            unsigned jumps[]={duo.jump[0],duo.jump[1]};
            duo.jump[0]=duo.jump[1]=0;
            unsigned owners[8]{},stomp[2]{};bool second=false,both=false;
            bool escape[2]{};
            ghview::escaping[0]=ghview::escaping[1]=false;
            for(unsigned i=0;i<8;i++){
                auto e=0x56838cu+0x44*i;
                if((rd32(r,e)&0x201)!=1 || rd32(r,e+12)!=1)continue;
                owners[i]=rd32(r,e+36)==3?unsigned(rd32(r,duo.two+0x165c)==e):ownerFor(r,e);
                auto cb=rd32(r,e+16);
                if(cb==0x2dca58 || cb==0x2dccd0){
                    if(jumps[1] && (!jumps[0] || (press[1] && !press[0])))owners[i]=1;
                    else if(jumps[0])owners[i]=0;
                    if(jumps[owners[i]])wr32(r,e+16,jumps[owners[i]]);
                }
                if(rd32(r,e+16)==0x2dbca0 && rd32(r,e+28)==4 && !rd32(r,e+36))
                    stomp[!owners[i]]=rd32(r,e+20);
                if(rd32(r,e+32)==16 && owners[i]<2)ghview::escaping[owners[i]]=escape[owners[i]]=true;
                if(rd32(r,e+24)==10 && rd32(r,e+28)==0x12 && rd32(r,e+36)==0){
                    auto em=rd32(r,e+20);
                    // Suppress stale B entries for the occupied victim before
                    // the free player's native pass can initiate another catch.
                    if(em && inRam(em,0x700) && bossCallback(rd32(r,em+0x564))){
                        bool occupied=false;
                        for(auto pl:{duo.one,duo.two})
                            occupied|=rd32(r,pl+0x694)==em && bossMode(rd32(r,em+0x564),rd16(r,pl+0x2f4));
                        if(occupied){owners[i]=2;continue;}
                    }
                    if(press[!owners[i]] && !press[owners[i]] && canJoin(r,!owners[i],em))owners[i]=!owners[i];
                    duo.pummel[owners[i]]=em;duo.lastB[owners[i]]=duo.ticks;
                }
                second|=owners[i]==1;
                both|=rd32(r,e+16)==exitDoor;
            }
            for(unsigned i=0;i<8;i++){
                unsigned e=0x56838c+0x44*i;
                if(owners[i]<2 && escape[owners[i]] && rd32(r,e+32)!=16 && rd32(r,e+32)<4)owners[i]=2;
            }
            auto save=[&](unsigned side){
                legend[side]={r[hud+0x1415],rd32(r,hud+0x1464),bool(r[hud+0x1414]&1),rd32(r,hud+0x1420),rd32(r,hud+0x1424)};
            };
            legend[1]={};
            if(second){
                auto cpu=*c;
                ActionMask mask(r,owners,1);
                PadScope pad(r);WheelScope bank(r,true);FreeActor local(r,true);
                HeatScope heat(r,true);
                r[hud+0x1414]&=~1u;
                // The shared list can contain a door and a different P2 action.
                // nativeEvent already routes the actual door to the story actor.
                if(press[1]){
                    ManualScope owner;
                    actionTick(r,&cpu,rt);
                }else actionTick(r,&cpu,rt);
                save(1);
            }
            {
                ActionMask mask(r,owners,0);
                FreeActor local(r,false);
                r[hud+0x1414]&=~1u;actionTick(r,c,rt);save(0);
            }
            if(!both && !ghview::script(rd32(r,0x747a84)) && !ghview::cannonGame){
                for(unsigned i=0;i<2;i++){
                    if(!jumps[i] || ghview::paused[i] || escape[i])continue;
                    auto actor=i?duo.two:duo.one;
                    if(rd16(r,actor+0x2f4) || rds16(r,actor+0x54a)<=0)continue;
                    if(legend[i].visible)continue;
                    if(!legend[i].visible)legend[i]={0,jumps[i]==0x2dca58?0x3019u:0x301au,true};
                    if(!press[i])continue;
                    auto run=[&](){
                        auto fn=rt->lookupFunction(jumps[i]);
                        if(!fn)return;
                        auto cpu=*c;cpu.pc=jumps[i];
                        FreeActor allow(r,i!=0);
                        fn(r,&cpu,rt);
                    };
                    if(i){ManualScope owner;PadScope pad(r);HeatScope heat(r,true);run();}else run();
                }
            }
            ghview::inviteMask=0;
            if(!both && !duo.joint.enemy && !duo.boss.enemy && !ghview::script(rd32(r,0x747a84))){
                for(unsigned side=0;side<2;side++){
                    auto lead=side?duo.one:duo.two;
                    auto guest=side?duo.two:duo.one;
                    unsigned mode=rd16(r,lead+0x2f4),target=rd32(r,lead+0x694);
                    bool special=target && inRam(target,0x695) && bossMode(rd32(r,target+0x564),mode);
                    if(escape[side] || ghview::paused[side] || ghview::cannonGame)continue;
                    auto down=stomp[side];
                    if(!down && mode==0x1100 && !ghview::paused[!side])down=rd32(r,lead+0x640);
                    if(down && inRam(down,0x695) && rd16(r,down+0x2fe)>=0x200 && rd16(r,down+0x2fe)<0x300 && canJoin(r,side,down) && (!legend[side].visible || legend[side].text==0x3015)){
                        auto p=rd32(r,guest+0xf0),q=rd32(r,down+0xf0);
                        if(std::hypot(rdf(r,p)-rdf(r,q),rdf(r,p+8)-rdf(r,q+8))<=1.45f){
                            legend[side]={0,0x3015,true};
                            if(press[side])partnerAction(r,c,rt,side,down,0);
                            continue;
                        }
                    }
                    bool running=(mode==0x3800 || special) && !ghview::paused[!side] && r[lead+0x2f6]<4;
                    auto em=running?rd32(r,lead+0x694):duo.pummel[!side];
                    if(running && !em)em=rd32(r,lead+0x640);
                    if(!running && duo.lastB[!side]!=duo.ticks)continue;
                    if(!em || !canJoin(r,side,em))continue;
                    // Keep the native solo offer and its ownership routing intact.
                    if(ghview::demonElvis(duo.room,rd32(r,em+0x564)))continue;
                    // Preserve a distinct interaction, but a stale Pummel/mash
                    // legend must not hide the join invitation on the other HUD.
                    auto &hint=legend[side];
                    if(hint.visible && (hint.kind==4 || (hint.text==0x3023 && duo.lastB[side]==duo.ticks && duo.pummel[side]!=em)))continue;
                    if(hint.visible && hint.text!=0x3023 && hint.text!=0x3025)continue;
                    if(!running){hint={0,0x3023,true};continue;}
                    if(special){
                        if(press[side])partnerAction(r,c,rt,side,em,mode);
                        if(!duo.boss.enemy){ghview::inviteMask=1u<<side;hint={};}
                        break;
                    }
                    if(press[side])joinPummel(r,c,rt,side,em);
                    if(!duo.joint.enemy){
                        ghview::inviteMask=1u<<side;
                        hint={};
                    }
                }
            }
            if(both && !escape[0] && !escape[1] && duo.prompt==2 && legend[0].kind!=4 && legend[1].kind!=4)legend[1]=legend[0]=legend[1].visible?legend[1]:legend[0];
            // Exercise both sprite banks without triggering a real grab or callback.
            if(duo.ticks>=10 && duo.ticks<46 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_HINTS")){
                unsigned spin=duo.ticks<28;
                for(unsigned i=0;i<2;i++){
                    auto cpu=*c;cpu.pc=0x1f7680;
                    unsigned e=0x56838c;
                    unsigned prev=rd32(r,e+32),txt=rd32(r,e+28);
                    wr32(r,e+32,i==spin?16:0);wr32(r,e+28,i==spin?0x1b:0x12);
                    SET_GPR_U32((&cpu),5,e);showAction(r,&cpu,rt);
                    wr32(r,e+32,prev);wr32(r,e+28,txt);save(i);
                }
                auto &p=legend[0];r[hud+0x1415]=p.kind;wr32(r,hud+0x1464,p.text);
                wr32(r,hud+0x1420,p.x);wr32(r,hud+0x1424,p.y);
            }
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%30==0 && (second||legend[0].visible))
                KM_INFO(Game,"Dual actions t="<<duo.ticks<<" labels="<<std::hex<<legend[0].text<<","<<legend[1].text<<" slots="<<rd32(r,duo.one+0x165c)<<","<<rd32(r,duo.two+0x165c));
        }
        // R700 has two solid objectives and three mirages. Only the latter
        // run this distance fade. Keep the room's random choice and hit data.
        GuestFunction towerFade=nullptr;
        void towerView(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto obj=GPR_U32(c,4);
            if(c->pc!=0x1721d0 || duo.room!=0x700 || !obj || !inRam(obj,0xda2) ||
               rd16(r,obj+0x2fe)!=0x40e || !pairReady(r))
                return towerFade(r,c,rt);
            if(!r[obj+0xd9b]){
                // A second body can slip inside the solid base while the native
                // collision pass services P1. Leave damage and destruction native.
                auto p=rd32(r,duo.two+0xf0),q=rd32(r,obj+0xf0);
                if(!r[obj+0x2f4] && rds16(r,obj+0xd98)>0 && p && q &&
                   inRam(p,12) && inRam(q,12) && !ghview::script(rd32(r,0x747a84)) &&
                   !ghview::paused[1] && !r[duo.two+0x2f4] && rds16(r,duo.two+0x54a)>0 &&
                   std::abs(rdf(r,p+4)-rdf(r,q+4))<1.2f){
                    float x=rdf(r,p)-rdf(r,q),z=rdf(r,p+8)-rdf(r,q+8);
                    float len=std::hypot(x,z);
                    if(len<1.28f){
                        if(len<.001f){x=0;z=-1;len=1;}
                        wrf(r,p,rdf(r,q)+1.28f*x/len);
                        wrf(r,p+8,rdf(r,q+8)+1.28f*z/len);
                    }
                }
                return towerFade(r,c,rt);
            }
            if(!nearestSide(r,obj))return towerFade(r,c,rt);
            struct RestorePlayer {
                uint8_t *ram; unsigned prior;
                ~RestorePlayer(){wr32(ram,genePtr,prior);}
            } restore{r,rd32(r,genePtr)};
            wr32(r,genePtr,duo.two);
            towerFade(r,c,rt);
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%30<2)
                KM_INFO(Game,"Mirage P2 "<<std::hex<<obj<<" phase "<<int(r[obj+0x2f5])<<" tint "<<rdf(r,obj+0x24c));
        }
        template<uint32_t addr> void objectPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto fn=objectMoves.at(addr);
            auto obj=GPR_U32(c,4);
            if(c->pc!=addr || !pairReady(r) || !inRam(obj,0x680))return fn(r,c,rt);
            bool useTwo=nearestSide(r,obj);
            const auto near=useTwo?duo.two:duo.one;
            const auto other=useTwo?duo.one:duo.two;
            if(ghview::finishing(rd32(r,near+0x2f4)) && rd32(r,near+0x694)!=obj &&
               !ghview::paused[!useTwo] && !rd16(r,other+0x2f4) && rds16(r,other+0x54a)>0 &&
               (addr!=0x1c0678 || !r[obj+0x674]))useTwo=!useTwo;
            if(addr==0x1bf518 && std::getenv("GHR_DUO_TEST") && duo.ticks>=44 && duo.ticks<=46){
                auto pos=rd32(r,obj+0xf0);
                if(inRam(pos,12))KM_INFO(Game,"GUIDE "<<std::hex<<obj<<" pos="<<rdf(r,pos)<<","<<rdf(r,pos+4)<<","<<rdf(r,pos+8));
            }
            if(addr==0x1c0678 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_ITEM") && duo.ticks%15==0)
                KM_INFO(Game,"ITEM side="<<useTwo<<" tick="<<duo.ticks<<" obj="<<std::hex<<obj<<" state="<<rd32(r,obj+0x2f4)<<" type="<<rd32(r,obj+0x670)<<" got="<<int(r[obj+0x674]));
            if(addr==0x1c0678 && r[obj+0x674] && duo.pickups.count(obj))useTwo=duo.pickups[obj];
            else if(addr==0x1c0678)duo.pickups[obj]=useTwo;
            if(int holder=carrierOf(r,obj);holder>=0)useTwo=holder!=0;
            // Keep the initiating pad through the object's animation, even if
            // the other actor walks closer. Release at the native camera end.
            if constexpr(addr==0x1a4650){
                auto it=duo.localSwitches.find(obj);
                if(it!=duo.localSwitches.end()){
                    if(it->second==rd32(r,obj+0x214) && rds16(r,duo.two+0x54a)>0)useTwo=true;
                    else if(it->second!=rd32(r,obj+0x214))duo.localSwitches.erase(it);
                }
            }
            FreeActor allowOffer(r,useTwo,obj);
            if(!useTwo || rd32(r,genePtr)==duo.two)return fn(r,c,rt);
            PadScope scope(r);
            auto save=rd32(r,0x569b70);
            if(!inRam(save,0xb0)|| !companion.ready)return fn(r,c,rt);
            HeatScope resourceHeat(r,true);
            Meters main;main.readStats(r,save);companion.pool.writeStats(r,save);
            auto hp=rd32(r,save+0x84);wr32(r,save+0x84,rd16(r,duo.two+0x54a));
            auto restore=[&]{
                companion.pool.readStats(r,save);main.writeStats(r,save);wr32(r,save+0x84,hp);
            };
            try{fn(r,c,rt);}catch(...){restore();throw;}
            restore();
        }
        GuestFunction effectFan=nullptr;
        void splitEffectFan(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            // The same effect can submit an ordinary fan after the screen-copy branch.
            if(c->pc==0x2ff748 && GPR_U32(c,31)==0x2f1120 && ghview::enabled() &&
               pairReady(r) && !(rd32(r,0x747a84)&0x6a000000u)){
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"SPLIT secondary fan");
                SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return;
            }
            effectFan(r,c,rt);
        }
        GuestFunction pictureFan=nullptr;
        void splitFan(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            // esp07 zoom and attack afterimages sample the last *displayed* picture.
            // Do not submit their textured fan while alternating the two cameras.
            if(c->pc==0x2ff8a0 && ghview::enabled() && pairReady(r) && !(rd32(r,0x747a84)&0x6a000000u)){
                if(std::getenv("GHR_DUO_TEST")){
                    static uint32_t last=0;
                    if(last!=GPR_U32(c,31)){last=GPR_U32(c,31);KM_INFO(Game,"SPLIT fan "<<std::hex<<last);}
                }
                SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return;
            }
            pictureFan(r,c,rt);
        }
        void filterPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(c->pc!=0x2a0940 || !ghview::enabled() || !pairReady(r) || (rd32(r,0x747a84)&0x6a000000u))return filterMain(r,c,rt);
            // Frame feedback mixes both cameras during grabs, punishes and the return from a cut.
            auto mask=rd32(r,0x747a80);
            wr32(r,0x747a80,mask|0x04000000);
            try{filterMain(r,c,rt);}catch(...){wr32(r,0x747a80,mask);throw;}
            wr32(r,0x747a80,mask);
        }

        // cScenario_waitCam yields between polls. Only release a stalled motion:
        // active clips (including long ones) keep resetting the progress counter.
        GuestFunction cameraEnded=nullptr;
        void doorCamera(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            const auto scene=GPR_U32(c,4),sp=GPR_U32(c,29)&0x1fffffffu,ra=GPR_U32(c,31);
            if(c->pc!=0x2c4040 || !inRam(sp,8) || !pairReady(r) || !ghview::enabled() ||
               scene!=rd32(r,0x3c2f84) || !inRam(scene,0x112) || duo.room!=rd16(r,0x747a50))
                return cameraEnded(r,c,rt);
            const auto caller=ra==0x2c40ac?rd32(r,sp):ra;
            const bool room=caller>=0x799080 && caller<0x7a8080;
            if(!room && caller!=0x2c42a0)return cameraEnded(r,c,rt);
            const bool simulate=std::getenv("GHR_DUO_TEST")&&std::getenv("GHR_TEST_DOOR_STALL")&&ra==0x2c40ac;
            if(simulate){SET_GPR_U32(c,2,0);c->pc=ra;}
            else cameraEnded(r,c,rt);
            if(c->pc!=ra)return;
            if(GPR_U32(c,2)){
                if(duo.doorWait && std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Camera ended room="<<std::hex<<duo.room<<" site="<<caller);
                duo.doorWait=0;return;
            }
            // cMotCamera +3A4 clip and +3A8 clock, advanced by func_139180.
            const auto motion=rd32(r,0x463924),clock=rd32(r,0x463928);
            if(!duo.doorWait||duo.camSite!=caller||duo.clip!=motion||duo.clock!=clock){
                duo.camSite=caller;duo.clip=motion;duo.clock=clock;duo.doorWait=1;
                return;
            }
            // STA_SUSPEND stays set for the entire R102 door shot (45010040).
            // Only actual subscreens, room transfers and movies suspend polling.
            if(rd32(r,0x747a84)&0x0a002000u){duo.doorWait=0;return;}
            if(++duo.doorWait>=240 && r[scene+0x111]){
                r[scene+0x111]=0;
                SET_GPR_U32(c,2,1);duo.doorWait=0;
                KM_INFO(Game,"Recovered stalled scenario camera room="<<std::hex<<duo.room<<" site="<<caller);
            }
        }
        GuestFunction areaHit=nullptr,pointHit=nullptr;
        // Test only: simulate the clear count and enemy check before the door.
        void testR102(uint8_t *r,R5900Context *c,PS2Runtime *){
            if(duo.room!=0x102 || duo.ticks<70 || GPR_U32(c,31)!=0x799d08)return;
            auto data=rd32(r,0x5e8658);
            if(inRam(data,0x1614))wr32(r,data+0x1610,6);
            SET_GPR_U32(c,16,0);
        }
        void roomHit(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto manager=GPR_U32(c,4),id=GPR_U32(c,5),ra=GPR_U32(c,31);
            bool gate=c->pc==0x2c2a98 && pairReady(r) && duo.room==0x100 && ra>=0x79a230 && ra<0x79c110 && !GPR_U32(c,6) && manager==0x5fea60 && pointHit;
            areaHit(r,c,rt);
            if(ra==0x799d48 && duo.room==0x102 && duo.ticks>70 && c->pc==ra && id==15 &&
               std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_DOOR3")){
                KM_INFO(Game,"Test R102 area 15");SET_GPR_U32(c,2,1);return;
            }
            if(!gate || c->pc!=ra || GPR_U32(c,2) || rds16(r,duo.two+0x54a)<=0)return;
            // Room 100 queries the first street trigger. Test P2 against the same volume.
            SET_GPR_U32(c,4,manager);SET_GPR_U32(c,5,rd32(r,duo.two+0xf0));SET_GPR_U32(c,6,id);
            c->pc=0x2c2f08;
            pointHit(r,c,rt);
            // Simulate only the prerequisite count in an isolated test. Leave the
            // real proximity test, room coroutine and camera path intact.
            if(ra==0x79b790 && id==2 && duo.ticks>=110 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_GATE"))
                SET_GPR_U32(c,16,0);
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%120<2)
                KM_INFO(Game,"GATE P2 id="<<id<<" result="<<GPR_U32(c,2)<<" pc="<<std::hex<<c->pc);
        }
        
        struct DustBank {
            unsigned base=0;
            bool live(uint8_t *r,unsigned key)const{
                return base && rd32(r,base-12)==key && xram_heap::blockRoom(r,base)>=0x2f0*16;
            }
        };
        static DustBank dust[2][4]{};
        GuestFunction startParticles=nullptr,drawParticles=nullptr;
        void hitParticles(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            unsigned sp=GPR_U32(c,29),n=GPR_U32(c,4),src=GPR_U32(c,5);
            if(c->pc==0x3066d0 && GPR_U32(c,31)==0x3066ac && pairReady(r) &&
               inRam(sp,0x100) && n && n<=16 && inRam(src,n*0x2f0) && !GPR_U32(c,6)){
                unsigned ra=rd32(r,sp+0x90),actor=rd32(r,sp+0xe0);
                unsigned kind=GPR_U32(c,9),id=GPR_U32(c,11);
                unsigned slot=ra==0x109ccc && kind==0x58 && id==42?0:
                    ra==0x109ccc && kind==0x63 && id==14?1:
                    ra==0x109c94 && kind==0xa8 && id==14?2:
                    ra==0x109d30 && kind==0xbd && id==4?3:4;
                if(kind==0x58 && id==42 && std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_DUST")){
                    slot=0;actor=duo.ticks<150?duo.one:duo.two;
                }
                if(slot<4 && (actor==duo.one || actor==duo.two)){
                    unsigned side=actor==duo.two,key=0x44555330+side*4+slot;
                    auto &bank=dust[side][slot];
                    if(!bank.live(r,key))bank.base=xram_heap::alloc(r,16*0x2f0,128,key);
                    if(bank.base){
                        std::memcpy(r+bank.base,r+src,n*0x2f0);
                        SET_GPR_U32(c,5,bank.base);
                        if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Dust owner="<<side<<" records="<<n);
                    }
                }
            }
            startParticles(r,c,rt);
        }
        void viewParticles(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(c->pc!=0x2fb310 || !pairReady(r) || !ghview::partner || ghview::script(rd32(r,0x747a84)))
                return drawParticles(r,c,rt);
            unsigned other=ghview::side?0:1,base[4]{},count=0;
            for(unsigned i=0;i<4;i++){
                auto &b=dust[other][i];
                if(b.live(r,0x44555330+other*4+i))base[count++]=b.base;
            }
            if(!count)return drawParticles(r,c,rt);
            // TransEsp reads three bitmaps. Mask only its draw pass, never MoveEsp.
            struct Mask {
                uint8_t *r; unsigned old[32];
                explicit Mask(uint8_t *p):r(p){std::memcpy(old,r+0x71b840,sizeof old);}
                ~Mask(){std::memcpy(r+0x71b840,old,sizeof old);}
            } mask(r);
            unsigned blocked=0;
            for(unsigned j=0;j<32;j++){
                unsigned bits=rd32(r,0x71b7c0+4*j),hide=0;
                if(!bits)continue;
                for(unsigned k=0;k<32;k++)if(bits&(0x80000000u>>k)){
                    auto def=rd32(r,0x61b7c0+(32*j+k)*0x400+0x110);
                    for(unsigned t=0;t<count;t++)if(def-base[t]<16*0x2f0){
                        hide|=0x80000000u>>k;++blocked;break;
                    }
                }
                if(hide)wr32(r,0x71b840+4*j,mask.old[j]|hide);
            }
            if(blocked && std::getenv("GHR_DUO_TEST") && duo.ticks%10<2)
                KM_INFO(Game,"Dust masked view="<<ghview::side<<" n="<<blocked<<" t="<<duo.ticks);
            drawParticles(r,c,rt);
        }
        GuestFunction setEffect=nullptr;
        void dodgeFx(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto actor=GPR_U32(c,6),id=GPR_U32(c,5);
            if(c->pc==0x306528 && pairReady(r) && (actor==duo.one||actor==duo.two) && std::getenv("GHR_DUO_TEST"))
                KM_INFO(Game,"ACTOR FX side="<<(actor==duo.two?2:1)<<" id="<<id<<" caller="<<std::hex<<GPR_U32(c,31));
            if(c->pc==0x306528 && pairReady(r) && (actor==duo.one||actor==duo.two) &&
               ((!GPR_U32(c,4) && id>=0x15 && id<=0x18) ||
                (id>=40 && id<=43 && (id!=40 || (rd32(r,actor+0x2f4)&0xff00)==0x700) && GPR_U32(c,31)==0x14fcc4))){
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"DODGE FX "<<id);
                SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return;
            }
            setEffect(r,c,rt);
        }
