// Morebs | 26/12/2026 | Double Hell | GPL-3.0
// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
        // Transient player resources used by the original game, separate from the shared save.
        struct Meters {
            uint8_t rank[3]{}, heat[0x18]{}, orbs[6]{};
            void read(const uint8_t *r,uint32_t save){
                std::memcpy(heat,r+0x5cb000,sizeof heat);
                readStats(r,save);
            }
            void readStats(const uint8_t *r,uint32_t save){
                std::memcpy(rank,r+save+0x1c,3);
                std::memcpy(orbs,r+save+0xa8,sizeof orbs);
            }
            void write(uint8_t *r,uint32_t save) const{
                std::memcpy(r+0x5cb000,heat,sizeof heat);
                writeStats(r,save);
            }
            void writeStats(uint8_t *r,uint32_t save) const{
                std::memcpy(r+save+0x1c,rank,3);
                std::memcpy(r+save+0xa8,orbs,sizeof orbs);
            }
        };
        // The original cCockPlBar stores interpolation state, sprite entries and level effects.
        // Preserve a second copy at host addresses and only exchange its own entry arrays.
        struct BarImage {
            uint8_t local[0x274]{}, sprites[79*0xac]{}, delay[6]{};
            uint32_t base=0;
            bool capture(const uint8_t *r,uint32_t self){
                auto ptr=rd32(r,self+4);
                if(self!=0x4644e0 || rd32(r,self+0x80)!=0x41e620 || !inRam(ptr,sizeof sprites))return false;
                unsigned count=0;
                for(auto off:{0u,0xe0u,0x190u,0x210u}){
                    if(rd32(r,self+off+4)!=ptr+count*0xac)return false;
                    count+=rd32(r,self+off+12);
                }
                if(count!=79)return false;
                base=ptr;
                std::memcpy(local,r+self,sizeof local);std::memcpy(sprites,r+base,sizeof sprites);
                std::memcpy(delay,r+0x3bd6ec,4);
                return true;
            }
            void apply(uint8_t* r,uint32_t self) const{
                std::memcpy(r+self,local,sizeof local);std::memcpy(r+base,sprites,sizeof sprites);
                std::memcpy(r+0x3bd6ec,delay,4);
            }
        };
        struct SecondMeters {
            Meters pool;
            BarImage image,backup;
            uint32_t drawSave=0,drawHP=0;
            uint8_t drawRank[3]{};
            bool ready=false;
            unsigned updates=0,draws=0;
        } companion;
        bool pairReady(const uint8_t* r);
        // Enemy overhead gauges ask Getplayer for the distance and view angle.
        // Only redirect these two calls, leaving the AI target and global actor intact.
        GuestFunction getBarActor=nullptr;
        void barViewer(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            const auto ra=GPR_U32(c,31);
            // Only redirect the scenario's position query for the incoming enemies.
            // Keep the native movie camera, input lock and release on the story actor.
            if(c->pc==0x2db6b0 && (duo.scenePlayer || duo.waveSite==ra) &&
               ra>=0x799080 && ra<0x7a8080 && duo.room==rd16(r,0x747a50) && pairReady(r) &&
               ((duo.room==0x206 && ra==0x79a0fc) ||
                (rd32(r,ra)==0x8c4500f0 && rd32(r,ra+24)==0x0c0a57e0))){
                // Later waves reuse this site without crossing the volume again.
                auto p=rd32(r,duo.two+0xf0),q=rd32(r,duo.one+0xf0);
                if(!p || !q || !inRam(p,12) || !inRam(q,12) || rds16(r,duo.two+0x54a)<=0)
                    return getBarActor(r,c,rt);
                if(duo.scenePlayer==duo.two){
                    duo.waveSite=ra;
                    duo.waveX=rdf(r,p);duo.waveZ=rdf(r,p+8);
                }else{
                    auto range=[&](unsigned v){return std::hypot(rdf(r,v)-duo.waveX,rdf(r,v+8)-duo.waveZ);};
                    if(duo.waveSite!=ra || range(p)>=range(q))return getBarActor(r,c,rt);
                }
                getBarActor(r,c,rt);
                SET_GPR_U32(c,2,duo.two);
                if(duo.room==0x206 && ra==0x79a0fc)
                    ghview::arrival={0,duo.ticks,true};
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Scene approach P2 room="<<std::hex<<duo.room<<" site="<<ra);
                return;
            }
            if(c->pc==0x2db6b0 && duo.room==0x607 && rd16(r,0x747a50)==0x607 &&
               pairReady(r) && (ra==0x79a3a8 || ra==0x799ecc)){
                // 79A398 is shared by the prompt loop and the action itself.
                // It saves its caller at sp+0. Only the action owns a player.
                auto sp=GPR_U32(c,29);
                auto caller=ra==0x799ecc?ra:(inRam(sp,4)?rd32(r,sp):0u);
                unsigned i=GPR_U32(c,21),who=0;
                if((caller==0x799ebc || caller==0x799ecc) && i<3)
                    who=duo.brazierUser[i];
                if(caller==0x79972c){
                    auto torch=[&](unsigned pl){
                        auto w=rd32(r,pl+0x698);
                        return w && inRam(w,0x300) && rd16(r,w+0x2fe)==0x3b7;
                    };
                    if(!torch(duo.one) && torch(duo.two))who=duo.two;
                }
                if(who && (who==duo.one || who==duo.two)){
                    getBarActor(r,c,rt);
                    SET_GPR_U32(c,2,who);
                    if(caller==0x799ecc)duo.brazierUser[i]=0;
                    if(caller!=0x79972c && std::getenv("GHR_DUO_TEST"))
                        KM_INFO(Game,"Brazier "<<i<<" P"<<(who==duo.two?2:1)<<" site="<<std::hex<<caller);
                    return;
                }
            }
            if(c->pc==0x2db6b0 && duo.room==0x608 && pairReady(r) &&
               (ra==0x79a214 || ra==0x79a240 || ra==0x79a25c || ra==0x79a264)){
                auto k=GPR_U32(c,18);
                if(k<6 && duo.stone[k]){
                    const auto actor=duo.stone[k];
                    if(ra==0x79a240 || ra==0x79a264)duo.stone[k]=0;
                    getBarActor(r,c,rt);
                    SET_GPR_U32(c,2,actor);
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Stone actor P"<<(actor==duo.two?2:1)<<" at "<<std::hex<<ra);
                    return;
                }
            }
            if(c->pc!=0x2db6b0 || (ra!=0x28f13c && ra!=0x28f5e0) ||
               !ghview::enabled() || !pairReady(r))return getBarActor(r,c,rt);
            const unsigned side=ghview::side;
            const auto actor=side?duo.two:duo.one;
            getBarActor(r,c,rt);
            SET_GPR_U32(c,2,actor);
            if(std::getenv("GHR_DUO_TEST") && side){
                const auto enemy=(ra==0x28f13c?GPR_U32(c,19):GPR_U32(c,18));
                if(inRam(enemy,0x660)){
                    auto dist=[&](uint32_t obj){
                        return std::hypot(rdf(r,enemy+0xb0)-rdf(r,obj+0xb0),rdf(r,enemy+0xb8)-rdf(r,obj+0xb8));
                    };
                    static unsigned last=0;
                    if(dist(actor)<12 && dist(duo.one)>20 && duo.ticks-last>=30){
                        last=duo.ticks;
                        KM_INFO(Game,"Enemy HP viewer=2 d1="<<dist(duo.one)<<" d2="<<dist(actor)<<" hp="<<rd16(r,enemy+0x54a)<<" flash="<<(ra==0x28f5e0));
                    }
                }
            }
        }
        GuestFunction barMove=nullptr,barDraw=nullptr,enemyUpdate=nullptr;
        GuestFunction moneyDraw=nullptr;
        bool pauseHidesHud(R5900Context *c,unsigned entry){
            if(c->pc!=entry||!ghview::partner||!ghview::paused[ghview::side])return false;
            if(std::getenv("GHR_TEST_MENUS")&&duo.ticks%120<2)
                KM_INFO(Game,"PAUSE hide widget side="<<ghview::side<<" entry="<<std::hex<<entry);
            c->pc=GPR_U32(c,31);return true;
        }
        void moneyPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            // Both players use the native campaign wallet. Filter only its
            // draw pass (including +gold), never the pickup or payment.
            if(pauseHidesHud(c,0x143998))return;
            if(c->pc==0x143998 && ghview::enabled() && ghview::partner &&
               ghview::side==1 && !ghview::paused[0] && !ghview::cannonGame &&
               !ghview::script(rd32(r,0x747a84))){
                c->pc=GPR_U32(c,31);
                return;
            }
            moneyDraw(r,c,rt);
        }
        template<bool draw> void barPass(uint8_t* r,R5900Context* c,PS2Runtime* rt){
            if(draw&&pauseHidesHud(c,0x1430e8))return;
            auto original=draw?barDraw:barMove;
            uint32_t self=GPR_U32(c,4),save=rd32(r,0x569b70);
            if(c->pc!=(draw?0x1430e8u:0x142060u)||!companion.ready||!duo.two||!isGene(r,duo.two)||!inRam(save,0xb0))
                return original(r,c,rt);
            // The main save is also used by queued damage and healing callbacks.
            // The bar must compare the previous HP against its own actor only.
            if(ghview::endBar)ghview::endBar(r);
            if(!isGene(r,duo.one))return original(r,c,rt);
            const auto hp1=rd16(r,duo.one+0x54a);
            const auto hp2=rd16(r,duo.two+0x54a);
            if(hp1<=rd16(r,duo.one+0x548))wr32(r,save+0x84,hp1);
            auto& n=draw?companion.draws:companion.updates;
            if(++n<=4) KM_INFO(Game,"BAR draw="<<draw<<" view="<<ghview::side<<" tick="<<duo.ticks<<" self="<<std::hex<<self);
            // cIDBase animation uses the global frame parity at 60 fps. Updating one
            // bar per eye freezes the flash and level transition on the odd eye.
            R5900Context second{};
            if constexpr(!draw){
                second=*c;
                original(r,c,rt);
                if(c->pc!=GPR_U32((&second),31))return;
                if(std::getenv("GHR_DUO_TEST") && (duo.ticks%120==0 || (duo.ticks>=69 && duo.ticks<=74) || rd32(r,self+0x94)!=hp1))
                    KM_INFO(Game,"BAR primary hp="<<hp1<<" bar="<<rd32(r,self+0x94)<<" other="<<hp2<<" flash="<<rdf(r,0x3bd6ec)<<" max="<<rd16(r,duo.one+0x548));
                c=&second;
            }else if(!ghview::side)return original(r,c,rt);
            if(!companion.backup.capture(r,self)){
                if constexpr(!draw)return;
                if(n<10) KM_INFO(Game,"BAR capture failed vt="<<std::hex<<rd32(r,self+0x80)<<" ptr="<<rd32(r,self+4));
                return original(r,c,rt);
            }
            if(companion.image.base!=companion.backup.base)companion.image=companion.backup;
            companion.image.apply(r,self);
            Meters main;main.read(r,save);
            const auto hp=rd32(r,save+0x84),p=rd32(r,genePtr);
            companion.pool.write(r,save);wr32(r,save+0x84,rd16(r,duo.two+0x54a));wr32(r,genePtr,duo.two);
            // The original draw yields to the renderer and resumes in guest code.
            // Keep only the HUD object active until km_hud_region_end.
            if constexpr(draw){
                main.write(r,save);wr32(r,genePtr,p);
                companion.drawSave=save;companion.drawHP=hp;
                std::memcpy(companion.drawRank,main.rank,3);
                std::memcpy(r+save+0x1c,companion.pool.rank,3);
                // The original rank gauge and critical-health flash query the save again during draw.
                ghview::endBar=[](uint8_t *ram){
                    ghview::endBar=nullptr;
                    const auto data=companion.drawSave;
                    if(rd32(ram,0x569b70)==data){
                        wr32(ram,data+0x84,companion.drawHP);
                        std::memcpy(ram+data+0x1c,companion.drawRank,3);
                    }
                    if(rd32(ram,0x4644e4)==companion.backup.base){
                        companion.image.capture(ram,0x4644e0);
                        companion.backup.apply(ram,0x4644e0);
                    }
                };
                try {original(r,c,rt);}catch(...){if(ghview::endBar)ghview::endBar(r);throw;}
                return;
            }
            auto restore=[&]{
                if(std::getenv("GHR_DUO_TEST") && (n<10 || n%60==1 || (duo.ticks>=69 && duo.ticks<=74))) KM_INFO(Game,"BAR pass "<<draw<<" rank="<<rd16(r,save+0x1c)<<" icon="<<rd16(r,self+0x17c)<<" hp="<<rd32(r,self+0x94)<<" flash="<<rdf(r,0x3bd6ec)<<" heat="<<rdf(r,self+0x264)<<" pc="<<std::hex<<c->pc<<" save="<<save);
                companion.image.capture(r,self);companion.backup.apply(r,self);
                main.write(r,save);wr32(r,save+0x84,hp);wr32(r,genePtr,p);
            };
            try {original(r,c,rt);}catch(...){restore();throw;}
            restore();
        }
        // Give each enemy its own target for its complete AI update. A distance margin
        // avoids switching back and forth while the players cross paths.
        // Enemy logic and hit reactions read the active mode outside Gene's tick.
        // Exchange the full heat system, including the floor and mode, only once.
        bool secondHeat=false;
        struct HeatScope {
            uint8_t *r;
            bool prior;
            void exchange(){
                for(unsigned i=0;i<sizeof companion.pool.heat;++i)
                    std::swap(r[0x5cb000+i],companion.pool.heat[i]);
                secondHeat=!secondHeat;
            }
            HeatScope(uint8_t *ram,bool second):r(ram),prior(secondHeat){if(second!=prior)exchange();}
            ~HeatScope(){if(prior!=secondHeat)exchange();}
        };
        #include "duo_actions.inc"
        GuestFunction chooseAction=nullptr;
        void choosePass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(c->pc!=0x123938 || !pairReady(r) || !companion.ready || GPR_U32(c,4)!=duo.two || rd32(r,genePtr)==duo.two)
                return chooseAction(r,c,rt);
            PadScope pad(r);
            HeatScope heat(r,true);
            chooseAction(r,c,rt);
        }
        void contact(uint8_t *r,uint32_t source,uint32_t em){
            if(!pairReady(r) || !inRam(em,0x568))return;
            for(unsigned side=0;side<2;side++){
                auto pl=side?duo.two:duo.one;
                if(!ghview::finishing(rd32(r,pl+0x2f4)) || (pl!=source && rd32(r,pl+0x694)!=em))continue;
                auto q=rd32(r,em+0xf0),a=rd32(r,pl+0xf0);
                if(!inRam(q,12))continue;
                auto &s=ghview::strikes[side];
                if(s.age>=9)continue;
                float h=rdf(r,q+4)+1.24f;
                s={rdf(r,q)*.76f+rdf(r,a)*.24f,h,rdf(r,q+8)*.76f+rdf(r,a+8)*.24f,10,rds16(r,em+0x54a)<=0};
            }
        }
        // cSndSeVoice_Play uses the same listener for its obstruction test, pan and distance.
        // Move the listener only during this voice, leaving the actual sound owner intact.
        GuestFunction playVoice=nullptr;
        void audioPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto voice=GPR_U32(c,4);
            if(c->pc!=0x2ce588||!pairReady(r)||!inRam(voice,0x50)||!rd32(r,voice+0x10))
                return playVoice(r,c,rt);
            auto a=rd32(r,duo.one+0xf0),b=rd32(r,duo.two+0xf0);
            auto distance=[&](unsigned q){
                float d=0;
                for(unsigned k=0;k<12;k+=4){
                    float t=rdf(r,q+k)-rdf(r,voice+0x40+k); d+=t*t;
                }
                return d;
            };
            bool p2=distance(b)<distance(a);
            auto near=p2?b:a;
            if(distance(near)>144.f)return playVoice(r,c,rt);
            constexpr unsigned listener=0x5feec0;
            float backup[3];std::memcpy(backup,r+listener,sizeof backup);
            for(int i=0;i<3;i++){
                float x=rdf(r,near+i*4)+(i==1?1.3f:0.f);
                std::memcpy(r+listener+4*i,&x,4);
            }
            try{playVoice(r,c,rt);}catch(...){std::memcpy(r+listener,backup,sizeof backup);throw;}
            std::memcpy(r+listener,backup,sizeof backup);
        }
        // A voice may resume after a scheduler boundary, outside audioPass.
        // Centre nearby combat in the shared stereo mix, using the nearer player.
        GuestFunction panDistance=nullptr;
        void localPan(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto point=GPR_U32(c,5),dist=GPR_U32(c,6),pan=GPR_U32(c,7);
            if(c->pc!=0x2cf058||!pairReady(r)||!inRam(point,12)||!inRam(dist,2)||!inRam(pan,2))
                return panDistance(r,c,rt);
            auto range=[&](unsigned actor){
                auto pos=rd32(r,actor+0xf0);
                float x=rdf(r,point)-rdf(r,pos),y=rdf(r,point+4)-rdf(r,pos+4)-1.3f,z=rdf(r,point+8)-rdf(r,pos+8);
                return std::sqrt(x*x+y*y+z*z);
            };
            float d1=range(duo.one),d2=range(duo.two),d=std::min(d1,d2);
            if(!(d<=6.f))return panDistance(r,c,rt);
            uint16_t value=uint16_t(d+.5f);
            std::memcpy(r+dist,&value,2);
            r[pan]=r[pan+1]=0;
            if(std::getenv("GHR_DUO_TEST")&&d2<d1){
                static unsigned seen=0;
                if(seen++<16)KM_INFO(Game,"NEAR AUDIO P2 distance="<<d2<<" P1="<<d1);
            }
            c->pc=GPR_U32(c,31);
        }
        GuestFunction resolveDamage=nullptr;
        // Legacy Hard slots retain Double Hell. New retail Hard carries the slot's high flag.
        // Keep scripted rooms, challenges, training and minigames on retail rules.
        bool doubleHell(uint8_t *r){
            auto s=rd32(r,0x569b70);
            return s && inRam(s,0xbbc) && r[s+31]==2 && !(rd16(r,s+0xbba)&0x8000u) && duo.room>=0x100 && duo.room<=0x801 &&
                duo.room==rd16(r,0x747a50) && !ghview::cannonGame && !ghview::script(rd32(r,0x747a84));
        }
        bool hellEnemy(unsigned kind){
            return kind>=0x200 && kind<=0x26a;
        }
        // Keep both sides of the native HP ratio in sync. Never top up an
        // already wounded actor, or scale the same pool again after a pause.
        std::map<uint32_t,int> hellPools;
        void hellSpawn(uint8_t*r,unsigned em){
            auto kind=rd32(r,em+0x564);
            static const bool debugSpawn=std::getenv("GHR_DUO_TEST")!=nullptr;
            static unsigned lastRoom=0,lastTick=0;
            if(debugSpawn && hellEnemy(kind) && (duo.room!=lastRoom || duo.ticks-lastTick>=300)){
                lastTick=duo.ticks;lastRoom=duo.room;
                auto sv=rd32(r,0x569b70);
                if(sv && inRam(sv,0xbbc))KM_INFO(Game,"Level spawn id="<<int(r[sv+31])<<" mark="<<(rd16(r,sv+0xbba)>>15)<<" hell="<<doubleHell(r));
            }
            if(!hellEnemy(kind) || !doubleHell(r))return;
            int hp=rds16(r,em+0x54a),base=rds16(r,em+0x548);
            if(base<30 || base>12000 || hp!=base || hellPools[em]==base)return;
            bool heavy=(kind>=0x260 || base>=400);
            int value=base+(heavy?base*3/4:base*2/5);
            hellPools[em]=value;
            wr16(r,em+0x548,value);wr16(r,em+0x54a,value);
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Double Hell spawn "<<std::hex<<em<<" kind="<<kind<<std::dec<<" hp="<<base<<"->"<<value);
        }
        // Native player damage returns remaining life in v0. Only apply the
        // bonus after a real hit. A successful escape has no damage callback.
        GuestFunction hellPlayerBase=nullptr;
        struct HellGrab { unsigned actor=0,room=0,last=0; };
        HellGrab hellGrabs[2]{};
        void hellPlayerHit(uint8_t*r,R5900Context*c,PS2Runtime*rt){
            const unsigned pl=GPR_U32(c,4),ra=kamite::game::guest::siteOf(GPR_U32(c,31)),raw=GPR_U32(c,5);
            const bool grab=(ra==0x11b148 || (ra>=0x11bda4 && ra<=0x122638));
            const bool strike=ra==0x1024e4 || ra==0x109a10;
            if(c->pc!=0x12c0f8 || (!grab&&!strike) || !raw || raw>=10000 ||
               !pairReady(r) || !companion.ready || (pl!=duo.one && pl!=duo.two) || !doubleHell(r))
                return hellPlayerBase(r,c,rt);
            if(strike){
                unsigned src=GPR_U32(c,18);
                if(!src || src==duo.one || src==duo.two || !inRam(src,0x300) ||
                   rd16(r,src+0x2fe)<0x200 || rd16(r,src+0x2fe)>=0x300)
                    return hellPlayerBase(r,c,rt);
            }
            const int hp=rds16(r,pl+0x54a),cap=rds16(r,pl+0x548);
            hellPlayerBase(r,c,rt);
            int left=rds16(r,pl+0x54a);
            if(left<=0 || left>=hp || hp<=0 || cap<=0)return;
            int loss=hp-left;
            if(grab){
                auto &g=hellGrabs[pl==duo.two];
                bool fresh=g.actor!=pl || g.room!=duo.room || duo.ticks-g.last>90;
                g={pl,duo.room,duo.ticks};
                // The big minimum applies once per struggle, not per bite.
                loss=std::max(loss*2,fresh?(cap*55+99)/100:0);
            }else loss+=(loss+5)/10;
            int result=std::max(0,hp-loss);
            wr16(r,pl+0x54a,result);
            SET_GPR_U32(c,2,result);
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Hell hit P"<<(pl==duo.one?1:2)<<" grab="<<grab<<" hp="<<hp<<" native="<<left<<" final="<<result);
        }
        // Double Hell: scale once before native damage, not by weapon model.
        unsigned hellPercent(uint8_t*r,unsigned src,unsigned em,unsigned ra=0){
            // KnockWall recoil, stage crash and the two landing callbacks.
            if(ra==0x2721e4 || ra==0x2724d4 || ra==0x2723f4 || ra==0x25b118 || ra==0x2445b4)
                return 10;
            if(rd16(r,em+0x2f4)==0x301)return 10; // wall bounce
            // Double Hell: native finishers, including the separate grounded stomp.
            if(em && (!src || src==em || src==duo.one || src==duo.two)){
                auto stomping=[&](unsigned p){
                    return p && rd16(r,p+0x2f4)==0x1100 && rd32(r,p+0x640)==em;
                };
                if(em==duo.joint.enemy || em==duo.boss.enemy ||
                   (stomping(duo.one) && stomping(duo.two)))return 98;
                for(auto actor:{duo.one,duo.two}){
                    if(!actor || (src && src!=em && src!=actor))continue;
                    auto mode=rd16(r,actor+0x2f4);
                    if((mode==0x1100 || ghview::finishing(mode)) &&
                       (src==actor || rd32(r,actor+0x694)==em || rd32(r,actor+0x640)==em))return 82;
                }
            }
            auto roulette=[](unsigned mode){
                return mode>=0x1800 && mode<=0x2a00 && !(mode&255);
            };
            // A ranged reel may report the projectile instead of the striker.
            // Require an active reel and matching target. Keep pickups separate.
            if(src!=duo.one && src!=duo.two && em){
                unsigned type=src && inRam(src,0x300)?rd16(r,src+0x2fe):0;
                if(!src || src==em || type>=0x400){
                    for(auto pl:{duo.one,duo.two})
                        if(pl && roulette(rd16(r,pl+0x2f4)) &&
                           (rd32(r,pl+0x640)==em || rd32(r,pl+0x694)==em))return 80;
                }
            }
            if(!src || !inRam(src,0x300))return 20;
            if(src!=duo.one && src!=duo.two){
                auto type=rd16(r,src+0x2fe);
                if(type>=0x200 && type<0x300 && src!=em)return 100;
                return 20; // thrown items, projectiles and indirect impacts
            }
            auto held=rd32(r,src+0x698);
            if(held && inRam(held,0x300)){
                auto type=rd16(r,held+0x2fe);
                if(type>=0x300 && type<0x400)return 20;
            }
            auto mode=rd16(r,src+0x2f4);
            if(roulette(mode))return 80;
            return (rd32(r,src+0x15f4)&16)?85:72;
        }
        unsigned hellAmount(unsigned damage,unsigned pct){
            return damage?std::max(1u,(damage*pct+((pct==82||pct==98||pct==80||pct==85)?50u:0u))/100):0;
        }
        // Throws and scripted strikes may call the enemy HP method directly.
        // Exclude nested contact calls already reduced by damagePass.
        unsigned hellContactDepth=0;
        void hellDirect(uint8_t*r,R5900Context*c,PS2Runtime*){
            if(c->pc!=0x28fb88 || !pairReady(r) || !companion.ready || !doubleHell(r))return;
            unsigned em=GPR_U32(c,4),damage=GPR_U32(c,5),src=GPR_U32(c,6);
            if(!em || !inRam(em,0x568) || !hellEnemy(rd32(r,em+0x564)) ||
                rds16(r,em+0x548)<=0 || !damage || damage>=10000)return;
            auto ra=kamite::game::guest::siteOf(GPR_U32(c,31));
            if(hellContactDepth && ra>=0x20a178 && ra<0x20cac8)return;
            unsigned pct=hellPercent(r,src,em,ra);
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Hell direct ra="<<std::hex<<ra<<std::dec<<" dmg="<<damage<<" pct="<<pct);
            if(pct<100)SET_GPR_U32(c,5,hellAmount(damage,pct));
        }
        void damagePass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto em=GPR_U32(c,4);
            if(c->pc!=0x20a178 || !pairReady(r)||!companion.ready||!inRam(em,0x69c))return resolveDamage(r,c,rt);
            auto hit=rd32(r,em+0x698);
            auto src=inRam(hit,0x38)?rd32(r,hit+0x34):0;
            HeatScope heat(r,src==duo.two || (src!=duo.one && secondHeat));
            auto before=rds16(r,em+0x54a);
            // Scale this contact before the native HP and kill checks. The same
            // collision can reach several victims, so restore the original on exit.
            struct ContactDamage {
                uint8_t *ram; unsigned addr=0,raw=0;
                ~ContactDamage(){if(addr){wr32(ram,addr,raw);--hellContactDepth;}}
            } amount{r};
            if(before>0 && hit && inRam(hit,0x50) && doubleHell(r) &&
               hellEnemy(rd32(r,em+0x564)) && rds16(r,em+0x548)>0){
                auto pct=hellPercent(r,src,em);
                auto damage=rd32(r,hit+0x4c);
                if(pct<100 && damage && damage<10000){
                    unsigned adjusted=hellAmount(damage,pct);
                    amount.addr=hit+0x4c;amount.raw=damage;++hellContactDepth;
                    wr32(r,amount.addr,adjusted);
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Double Hell contact P"<<(src==duo.one?1:src==duo.two?2:0)<<" pct="<<pct<<" damage="<<damage<<"->"<<adjusted);
                }
            }
            auto prior=rd32(r,genePtr);
            if(src==duo.one||src==duo.two)wr32(r,genePtr,src);
            try{resolveDamage(r,c,rt);}catch(...){wr32(r,genePtr,prior);throw;}
            wr32(r,genePtr,prior);
            auto &joint=duo.joint;
            int after=rds16(r,em+0x54a);
            if(joint.enemy==em && em && (src==duo.one||src==duo.two) && after<before){
                if(joint.phase==1||joint.phase==3||joint.phase==5){
                    // Do not disable the entire chain after the first hit.
                    // Native contact windows already separate consecutive strikes.
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Joint contact phase="<<joint.phase<<" mode="<<std::hex<<rd32(r,em+0x2f4));
                }
                if(joint.phase==5 && !joint.impact){
                    auto pos=rd32(r,em+0xf0);
                    joint.hitX=rdf(r,pos);joint.hitZ=rdf(r,pos+8);joint.impact=duo.ticks;
                    // Use the formation centreline instead of the last fist's angle.
                    if(rd16(r,em+0x2f4)==0x401 && !r[em+0x2f6] && rd32(r,em+0x698)==hit){
                        float len=std::hypot(rdf(r,hit+16),rdf(r,hit+24));
                        if(len>.001f && len<100.f){
                            wrf(r,hit+16,-joint.x*len);wrf(r,hit+24,-joint.z*len);
                        }
                    }
                }
                // Double Hell already applies its own paired damage rate above.
                if(after>0 && !doubleHell(r)){
                    unsigned saved=joint.carry+unsigned(before-after);
                    wr16(r,em+0x54a,after+saved/6);joint.carry=saved%6;
                }
            }
            if(rds16(r,em+0x54a)<before){
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Coop damage P"<<(src==duo.two?2:src==duo.one?1:0)<<" hp="<<before<<"->"<<rds16(r,em+0x54a)<<" states="<<std::hex<<rd16(r,duo.one+0x2f4)<<","<<rd16(r,duo.two+0x2f4));
                contact(r,src,em);
            }
        }
        // cModel_Trans smooths the draw-distance factor (+2B7) on the shared
        // model. Alternating near/far cameras otherwise keeps it half transparent.
        namespace localmenu { bool drawPose(uint8_t*,R5900Context*,PS2Runtime*,GuestFunction); }
        GuestFunction modelTrans=nullptr;
        void enemyModel(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto m=GPR_U32(c,4);
            if(c->pc==0x14a3e8 && (m==duo.one||m==duo.two) && localmenu::drawPose(r,c,rt,modelTrans))return;
            if(c->pc!=0x14a3e8 || !ghview::enabled() || !inRam(m,0x568) ||
               !pairReady(r) || ((rd32(r,0x747a84)&0x6a000000u) &&
               !(ghview::arrival.active && duo.room==0x206 && m==ghview::arrival.actor &&
                 rd32(r,0x747a84)==0x45010040u)))return modelTrans(r,c,rt);
            const auto actor=ghview::side?duo.two:duo.one;
            // Reset only the distance channel for the current viewport's player.
            // The other view retains its native culling. Leave cinematic fades intact.
            const bool self=m && (m==actor || m==rd32(r,actor+0x68c)) &&
                !ghview::script(rd32(r,0x747a84)) && !ghview::cannonGame && rds16(r,actor+0x54a)>0;
            if(!self && (rd16(r,m+0x2fe)<0x200 || rd16(r,m+0x2fe)>=0x300 ||
               rds16(r,m+0x54a)<=0))return modelTrans(r,c,rt);
            const auto distance=rd16(r,m+0x2ae);
            const auto previous=r[m+0x2b7];
            const uint16_t farLimit=0x7fff;
            std::memcpy(r+m+0x2ae,&farLimit,2);
            r[m+0x2b7]=255;
            auto restore=[&]{std::memcpy(r+m+0x2ae,&distance,2);};
            try{modelTrans(r,c,rt);}catch(...){restore();throw;}
            restore();
            static const bool debugModel=std::getenv("GHR_DUO_TEST")!=nullptr;
            if(debugModel && (duo.ticks%120<2 || r[m+0x2b7]!=255))
                KM_INFO(Game,"MODEL side="<<ghview::side<<" em="<<std::hex<<m<<std::dec<<" depth="<<rd16(r,m+0x2ac)<<" limit="<<distance<<" before="<<int(previous)<<" after="<<int(r[m+0x2b7])<<" tint="<<rdf(r,m+0x24c));
        }
        GuestFunction cameraFade=nullptr;
        void enemyFade(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            const auto obj=GPR_U32(c,4);
            // The single camera occlusion pass also runs on enemies, after spawn
            // blending. A camera belonging to the other player cannot hide them.
            if(c->pc==0x2a87e8 && ghview::enabled() && pairReady(r) &&
               inRam(obj,0x568) && rd16(r,obj+0x2fe)>=0x200 && rd16(r,obj+0x2fe)<0x300 &&
               r[obj+0x2f4]<2 && rds16(r,obj+0x54a)>0 && !(rd32(r,0x747a84)&0x6a000000u)){
                if(std::getenv("GHR_DUO_TEST") && duo.ticks%180==0)
                    KM_INFO(Game,"COOP camera fade skipped "<<std::hex<<obj);
                wrf(r,obj+0x24c,1.f);
                wr32(r,obj+0x250,rd32(r,obj+0x250)&~0x10u);
                c->pc=GPR_U32(c,31);return;
            }
            cameraFade(r,c,rt);
        }
        struct Focus {uint32_t target=0,until=0,seen=0;};
        std::map<uint32_t,Focus> targets;
        void enemyPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            const auto em=GPR_U32(c,4),one=duo.one,two=duo.two;
            if(ghview::cannonGame || c->pc!=0x208be0 || !two || !isGene(r,one)|| !isGene(r,two)||!inRam(em,0x1690))
                return enemyUpdate(r,c,rt);
            auto ep=rd32(r,em+0xf0);
            if(!inRam(ep,12))return enemyUpdate(r,c,rt);
            auto distance=[&](uint32_t actor){
                auto pos=rd32(r,actor+0xf0);
                float dx=rdf(r,ep)-rdf(r,pos),dz=rdf(r,ep+8)-rdf(r,pos+8);
                return std::sqrt(dx*dx+dz*dz);
            };
            struct Hold {
                uint8_t *r; unsigned em,prior=ghview::heldVictim;
                Hold(uint8_t *ram,unsigned e):r(ram),em(e){
                    ghview::heldVictim=0;
                    if(duo.joint.enemy==em && pinned(r)){
                        ghview::heldVictim=em;placeJoint(r,em);
                    }
                }
                ~Hold(){
                    if(duo.joint.enemy==em && ghview::heldVictim==em && pinned(r))placeJoint(r,em);
                    ghview::heldVictim=prior;
                }
            } hold(r,em);
            hellSpawn(r,em);
            auto& f=targets[em];
            auto &arrival=ghview::arrival;
            if(arrival.active && duo.room==0x206 && !arrival.actor &&
               duo.ticks-arrival.tick<90 && (!f.seen || duo.ticks-f.seen>4) &&
               rds16(r,em+0x54a)>0 && std::hypot(rdf(r,ep)+18.f,rdf(r,ep+8)+26.f)<12.f)
                arrival.actor=em;
            struct Seen { Focus& f; ~Seen(){f.seen=duo.ticks;} } seen{f};
            bool a=rds16(r,one+0x54a)>0,b=rds16(r,two+0x54a)>0;
            // +640 is camera aim and can switch mid-throw. +694 is the
            // paired enemy used by FinisherState and MashMoves.
            auto holding=[&](uint32_t actor){
                return rd32(r,actor+0x694)==em && ghview::finishing(rd32(r,actor+0x2f4));
            };
            // Keep the victim bound to the same attacker in solo P2 and
            // joined boss mashes. Autonomous AI may resume after the loop.
            for(auto pl:{one,two}){
                if(holding(pl) && bossMode(rd32(r,em+0x564),rd16(r,pl+0x2f4)) &&
                   r[pl+0x2f6]<=7 && rds16(r,pl+0x54a)>0 && rds16(r,em+0x54a)>0 &&
                   !ghview::script(rd32(r,0x747a84))){
                    ghview::heldVictim=em;
                    break;
                }
            }
            // A grab reads the captive's analog input for the whole escape.
            if(f.target && (f.target==one||f.target==two) && r[f.target+0x2f4]==1 &&
               duo.ticks-f.seen<4 && (ghview::escaping[f.target==two] || distance(f.target)<2.5f) && !holding(one) && !holding(two)){
                f.until=duo.ticks+2;
            }
            else if(holding(one)||holding(two)){
                auto actor=duo.joint.enemy==em && ghview::heldVictim==em?duo.joint.lead:
                    (duo.boss.enemy==em?duo.boss.lead:(holding(one)?one:two));
                if(std::getenv("GHR_DUO_TEST") && f.target!=actor)KM_INFO(Game,"Finisher focus side="<<(actor==two));
                f={actor,duo.ticks+6};
            }
            else if(ghview::paused[0]!=ghview::paused[1]){
                const auto live=ghview::paused[0]?two:one;
                if(std::getenv("GHR_TEST_PREVIEW") && f.target!=live)
                    KM_INFO(Game,"Pause focus tick="<<duo.ticks<<" live="<<(live==two?2:1)<<" em="<<std::hex<<em);
                f={live,duo.ticks};
            }
            else if(rd32(r,two+0x640)==em)f={two,duo.ticks+36};
            else if(rd32(r,one+0x640)==em)f={one,duo.ticks+36};
            else if(!f.target||duo.ticks>=f.until||!a||!b){
                auto t=f.target;
                float d1=distance(one),d2=distance(two);
                float bias=t==two?0.85f:t==one?-0.85f:0.f;
                f.target=(b && (!a||d2<d1+bias))?two:one;
                if(f.target!=t&&std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"AGGRO em="<<std::hex<<em<<std::dec<<" P"<<(f.target==two?2:1)<<" dist="<<d1<<","<<d2);
                f.until=duo.ticks+36;
            }
            // Distance fading must use the nearer player even during target lock.
            struct Visible {
                uint8_t *r;
                uint32_t em;
                bool near;
                ~Visible(){
                    if(!near || !inRam(em,0x1869) || rds16(r,em+0x54a)<=0 ||
                       r[em+0x2f4]>=2 || (rd32(r,0x747a84)&0x6a000000u) ||
                       (rd32(r,em+0x16d0)&0x08000000u))return;
                    auto flags=rd32(r,em+0x250);
                    bool farFade=r[em+0x1868] && (rd32(r,em+0x16d0)&0x8000u);
                    if(farFade && rdf(r,em+0x24c)<1.f){
                        wrf(r,em+0x24c,1.f);
                        wr32(r,em+0x250,flags&~0x12u);
                    }
                }
            } visible{r,em,distance(two)<30.f && distance(one)>30.f};
            FreeActor available(r,f.target==two,em);
            if(f.target!=two)return enemyUpdate(r,c,rt);
            PadScope scope(r);
            auto before=rds16(r,em+0x568),edge=static_cast<int16_t>(duo.keys[2]>>16);
            auto save=rd32(r,0x569b70);
            if(!companion.ready || !inRam(save,0xb0))return enemyUpdate(r,c,rt);
            HeatScope heat(r,true);
            uint8_t oldRank[3];
            std::memcpy(oldRank,r+save+0x1c,3);
            std::memcpy(r+save+0x1c,companion.pool.rank,3);
            auto restoreRank=[&]{
                std::memcpy(companion.pool.rank,r+save+0x1c,3);
                std::memcpy(r+save+0x1c,oldRank,3);
            };
            try{enemyUpdate(r,c,rt);}catch(...){restoreRank();throw;}
            restoreRank();
            if(std::getenv("GHR_DUO_TEST") && (rd32(r,two+0x2f4)&255)==1 && (scope.old[2]&0xf00000 || edge&0xf0))
                KM_INFO(Game,"ESCAPE p1="<<((scope.old[2]>>20)&15)<<" p2="<<((edge>>4)&15)<<" count="<<before<<"->"<<rds16(r,em+0x568));
        }

        // The move step resolves +95 into 13 sprites before either camera draws.
        // Keep P2's sprite state and wiggle direction independent of P1.
        GuestFunction actButton=nullptr,actMove=nullptr;
        struct PromptBank{
            uint32_t widget=0,ptr[13]{};
            uint8_t sprites[13][0xac]{},direction=0;
            bool ready=false;
            bool bind(uint8_t *r,unsigned self){
                bool fresh=widget!=self;
                for(unsigned i=0;i<13;i++){
                    auto v=rd32(r,self+0xb0+i*4);
                    if(!v || !inRam(v,0xac)){widget=0;ready=false;return false;}
                    fresh|=v!=ptr[i];ptr[i]=v;
                }
                if(fresh){
                    widget=self;direction=r[0x3bd6e0];ready=false;
                    for(unsigned i=0;i<13;i++)std::memcpy(sprites[i],r+ptr[i],0xac);
                }
                return true;
            }
            void swap(uint8_t *r){
                std::swap(direction,r[0x3bd6e0]);
                for(unsigned i=0;i<13;i++)std::swap_ranges(sprites[i],sprites[i]+0xac,r+ptr[i]);
            }
        } promptBank;
        struct PromptScope{
            uint8_t *r;unsigned a,flags,text,x,y;
            PromptScope(uint8_t *ram,unsigned self,const Legend &p):r(ram),a(self),
              flags(rd32(r,a+0x94)),text(rd32(r,a+0xe4)),x(rd32(r,a+0xa0)),y(rd32(r,a+0xa4)){
                promptBank.swap(r);
                r[a+0x94]|=1;r[a+0x95]=p.kind;wr32(r,a+0xe4,p.text);
                if(p.x&&p.y){wr32(r,a+0xa0,p.x);wr32(r,a+0xa4,p.y);}
            }
            ~PromptScope(){
                promptBank.swap(r);wr32(r,a+0x94,flags);wr32(r,a+0xe4,text);
                wr32(r,a+0xa0,x);wr32(r,a+0xa4,y);
            }
        };
        void promptMove(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto self=GPR_U32(c,4);
            if(c->pc!=0x13bd40 || !pairReady(r) || self!=rd32(r,0x3bd6e8)+0x1380)return actMove(r,c,rt);
            promptBank.ready=false;
            if(legend[1].visible && promptBank.bind(r,self)){
                auto cpu=*c;
                PromptScope scope(r,self,legend[1]);
                actMove(r,&cpu,rt);
                promptBank.ready=true;
            }
            actMove(r,c,rt);
        }
        void promptPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto self=GPR_U32(c,4);
            if(c->pc!=0x13c168 || !pairReady(r) || self!=rd32(r,0x3bd6e8)+0x1380)return actButton(r,c,rt);
            const auto &p=legend[ghview::side];
            if(!p.visible){c->pc=GPR_U32(c,31);return;}
            auto trace=[&](){
                if(duo.ticks>=10 && duo.ticks<46 && std::getenv("GHR_DUO_TEST") && std::getenv("GHR_TEST_HINTS")){
                    unsigned mask=0;
                    for(unsigned i=0;i<13;i++){
                        auto ptr=rd32(r,self+0xb0+i*4);
                        if(ptr && inRam(ptr,0xac) && !(rd32(r,ptr+0x2c)&0x8000000))mask|=1u<<i;
                    }
                    KM_INFO(Game,"Duo prompt t="<<duo.ticks<<" side="<<unsigned(ghview::side)<<" kind="<<unsigned(r[self+0x95])<<" sprites="<<mask);
                }
            };
            if(ghview::side){
                if(!promptBank.bind(r,self)){c->pc=GPR_U32(c,31);return;}
                PromptScope scope(r,self,p);
                if(!promptBank.ready){
                    auto cpu=*c;cpu.pc=0x13bd40;actMove(r,&cpu,rt);promptBank.ready=true;
                }
                trace();return actButton(r,c,rt);
            }
            trace();actButton(r,c,rt);
        }

        GuestFunction rouletteDraw=nullptr,radarDraw=nullptr,radarMove=nullptr;
        bool selecting(uint8_t *r,uint32_t actor){
            return actor && isGene(r,actor) && (rd32(r,actor+0x2f4)&0xffff)==0x2b00;
        }
        // Keep each camera on its own retail lock. Acquire in all directions
        // when the player opens the wheel facing away from the encounter.
        void updateWheelTargets(uint8_t *r){
            const bool active=pairReady(r) && !ghview::script(rd32(r,0x747a84)) && !ghview::cannonGame;
            for(unsigned side=0;side<2;++side){
                auto pl=side?duo.two:duo.one;
                auto &lock=ghview::wheelTarget[side];
                if(!active || !selecting(r,pl)){lock=0;continue;}
                if(ghview::paused[side])continue;
                auto q=rd32(r,pl+0xf0),native=rd32(r,pl+0x640);
                if(!q || !inRam(q,12)){lock=0;continue;}
                uint32_t next=0;
                float best=49.f;
                for(const auto &[em,f]:targets){
                    if(!f.seen || duo.ticks-f.seen>4 || !inRam(em,0x1690) || rds16(r,em+0x54a)<=0)continue;
                    auto p=rd32(r,em+0xf0);
                    if(!p || !inRam(p,12))continue;
                    float x=rdf(r,p)-rdf(r,q),z=rdf(r,p+8)-rdf(r,q+8),d=x*x+z*z;
                    if(!(d>.0025f) || !std::isfinite(d))continue;
                    if(em==native){next=em;break;}
                    if(d>49.f || std::abs(rdf(r,p+4)-rdf(r,q+4))>2.f)continue;
                    if(em==lock || d<best){next=em;best=em==lock?0.f:d;}
                }
                lock=next;
                if(next && next!=native)wr32(r,pl+0x640,next);
            }
        }
        void clearInterruptedWheel(uint8_t*r,unsigned side){
            const auto actor=side?duo.two:duo.one;
            if(!wheel.hud || wheel.hud!=rd32(r,0x3bd6e8) || wheel.swapped!=bool(side) ||
               !actor || ghview::paused[side] || selecting(r,actor))return;
            const auto ui=wheel.hud+0xea0;
            const auto flags=rd32(r,ui+0x90);
            const auto stage=rd16(r,ui+0x41e);
            // Keep the normal closing animation (state 4), but never keep
            // an open menu after the actor has left selection for hitstun.
            if(r[actor+0x2f4]!=1 && !(stage>=1 && stage<=3))return;
            if(!stage && !(flags&0x60000000u))return;
            wr16(r,ui+0x41e,0);wr16(r,ui+0x420,0);
            wr32(r,ui+0x90,flags&~0x60000000u);
            if(side)duo.reelPress=0;
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Wheel interrupted P"<<side+1<<" stage="<<stage);
        }
        template<bool menu> void rightWidget(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(pauseHidesHud(c,menu?0x146328:0x144368))return;
            auto fn=menu?rouletteDraw:radarDraw;
            if(!pairReady(r)||c->pc!=(menu?0x146328u:0x144368u))return fn(r,c,rt);
            bool p2=ghview::side!=0;
            ReelRead choices(r,p2);
            WheelScope bank(r,p2);
            const bool live=selecting(r,p2?duo.two:duo.one);
            auto active=live || (wheel.hud && wheel.swapped==p2 && rd16(r,wheel.hud+0x12be)==4 && r[(p2?duo.two:duo.one)+0x2f4]!=1);
            if(menu!=active){c->pc=GPR_U32(c,31);return;}
            fn(r,c,rt);
        }
        void radarPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            if(!ghview::side || !duo.two || !isGene(r,duo.two) || c->pc!=0x143d20)
                return radarMove(r,c,rt);
            auto old=rd32(r,genePtr);wr32(r,genePtr,duo.two);
            try{radarMove(r,c,rt);}catch(...){wr32(r,genePtr,old);throw;}
            wr32(r,genePtr,old);
        }

        // Only the wheel owner's pose should run at 3%. Leave f20 alone:
        // it also times the wheel. f12 feeds the shared enemy/effect manager.
        void wheelRate(uint8_t *r,R5900Context *c,PS2Runtime*){
            if(GPR_U32(c,31)!=0x11481c || !pairReady(r) || ghview::script(rd32(r,0x747a84)))return;
            if(selecting(r,duo.one)==selecting(r,duo.two))return;
            c->f[12]=1.f;
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%10==0)KM_INFO(Game,"Coop wheel active owner="<<(selecting(r,duo.one)?1:2));
        }
        GuestFunction reelUpdate=nullptr;
        void reelPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            const auto save=rd32(r,0x569b70);
            if(c->pc!=0x145238 || !companion.ready || !pairReady(r) || !wheel.hud || GPR_U32(c,4)!=wheel.hud+0xea0 || !inRam(save,0xb0))
                return reelUpdate(r,c,rt);
            auto cpu=*c;
            const auto primary=rd32(r,padBase+0x1a4);
            const auto p1Edge=rd32(r,padBase+8);
            clearInterruptedWheel(r,0);
            const auto p2Edge=duo.reelPress;
            if(std::getenv("GHR_DUO_TEST") && ((p1Edge|p2Edge)&0x60) && (selecting(r,duo.one)||selecting(r,duo.two)))
                KM_INFO(Game,"Reel input t="<<duo.ticks<<" keys="<<std::hex<<p1Edge<<","<<p2Edge<<" cmd="<<primary<<" stages="<<rd16(r,wheel.hud+0x12be)<<","<<int(wheel.data[0x41e]));
            reelUpdate(r,c,rt);
            if(c->pc!=GPR_U32((&cpu),31))return;
            ReelRead choices(r,true);
            WheelScope bank(r,true);
            if(!bank.r)return;
            PadScope pad(r);
            auto lo=rd32(r,padBase+0x1a0),hi=rd32(r,padBase+0x1a4);
            clearInterruptedWheel(r,1);
            const auto edge=duo.reelPress;
            duo.reelPress=0;
            // cCockRoulette reads logical command bits 33/35 (confirm) and 40 (cycle).
            wr32(r,padBase+0x1a0,0);
            wr32(r,padBase+0x1a4,((edge&0x40)?2u:0u)|((edge&0x20)?8u:0u)|((edge&8)?0x100u:0u));
            HeatScope resourceHeat(r,true);
            Meters main;main.readStats(r,save);companion.pool.writeStats(r,save);
            auto restore=[&]{
                companion.pool.readStats(r,save);main.writeStats(r,save);wr32(r,padBase+0x1a0,lo);wr32(r,padBase+0x1a4,hi);
            };
            try{reelUpdate(r,&cpu,rt);}catch(...){restore();throw;}
            restore();
        }

        GuestFunction castMove=nullptr;
        void castPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto save=rd32(r,0x569b70);
            if(c->pc!=0x125f38 || !companion.ready || !selecting(r,duo.two) || !inRam(save,0xb0)
                || !rd32(r,duo.two+0x165c))return castMove(r,c,rt);
            auto cpu=*c;
            // The recompiler returns to the dispatcher on the move table's JR.
            // Finish the selected branch before switching actor or meter bank.
            auto runCast=[&](R5900Context *ctx){
                castMove(r,ctx,rt);
                if(ctx->pc>=0x126088 && ctx->pc<=0x12674c && ctx->pc!=GPR_U32(ctx,31))
                    castMove(r,ctx,rt);
            };
            runCast(c);
            if(std::getenv("GHR_DUO_TEST") && duo.ticks%15==0){
                auto slot=rd32(r,duo.two+0x165c);
                KM_INFO(Game,"Cast t="<<duo.ticks<<" pc="<<std::hex<<c->pc<<" ra="<<GPR_U32((&cpu),31)<<" slot="<<slot<<" choice="<<rd32(r,slot+44)<<" stages="<<rd16(r,wheel.hud+0x12be)<<","<<int(wheel.data[0x41e]));
            }
            if(c->pc!=GPR_U32((&cpu),31))return;
            ReelRead choices(r,true);
            WheelScope bank(r,true);
            auto old=rd32(r,genePtr),hp=rd32(r,save+0x84);
            HeatScope resourceHeat(r,true);
            Meters main;main.readStats(r,save);companion.pool.writeStats(r,save);
            wr32(r,genePtr,duo.two);wr32(r,save+0x84,rd16(r,duo.two+0x54a));
            SET_GPR_U32((&cpu),4,duo.two);
            auto restore=[&]{
                companion.pool.readStats(r,save);main.writeStats(r,save);
                wr32(r,genePtr,old);wr32(r,save+0x84,hp);
            };
            // The native camera can drop P2's aim during simultaneous selection.
            // For targeted moves only, recover a nearby live enemy in front.
            auto slot=rd32(r,duo.two+0x165c);
            auto choice=rd32(r,slot+44);
            if(choice<31 && rd32(r,0x41ca80+4*choice)==0x125fac){
                auto q=rd32(r,duo.two+0xf0);
                auto yaw=rdf(r,duo.two+0x104);
                float best=49.f;
                uint32_t candidate=0,aim=rd32(r,duo.two+0x640);
                for(auto& [em,f]:targets){
                    if(!f.seen || duo.ticks-f.seen>2 || rds16(r,em+0x54a)<=0 || !inRam(rd32(r,em+0x214),0x70))continue;
                    auto p=rd32(r,em+0xf0);
                    if(!inRam(p,12) || std::abs(rdf(r,p+4)-rdf(r,q+4))>2.f)continue;
                    auto x=rdf(r,p)-rdf(r,q),z=rdf(r,p+8)-rdf(r,q+8);
                    float d=x*x+z*z;
                    if(em==aim && d<=49.f){candidate=aim;break;}
                    if(d<best && x*std::sin(yaw)+z*std::cos(yaw)>0){candidate=em;best=d;}
                }
                if(candidate)wr32(r,duo.two+0x640,candidate);
                if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Cast aim "<<std::hex<<aim<<" candidate="<<candidate<<" actor="<<GPR_U32(c,4));
            }
            try{runCast(&cpu);}catch(...){restore();throw;}
            if(choice<31 && std::getenv("GHR_DUO_TEST"))
                KM_INFO(Game,"Cast result t="<<duo.ticks<<" choice="<<choice<<" pc="<<std::hex<<cpu.pc<<" modes="<<rd32(r,duo.one+0x2f4)<<","<<rd32(r,duo.two+0x2f4));
            restore();
        }

        GuestFunction addHeat=nullptr;
        void hitReward(uint8_t *r,R5900Context *c,PS2Runtime *rt){
            auto ra=GPR_U32(c,31);
            // cEm00 damage resolves after both actors update. s4 holds the hit source.
            if(!duo.two || !companion.ready || c->pc!=0x2a9978 || (ra!=0x20a4cc && ra!=0x20a500 && ra!=0x20a518))
                return addHeat(r,c,rt);
            auto source=GPR_U32(c,20);
            contact(r,source,GPR_U32(c,17));
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"HIT source="<<std::hex<<source<<" p2="<<duo.two<<" caller="<<ra);
            HeatScope heat(r,source==duo.two || (source!=duo.one && secondHeat));
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"HIT mode="<<int(r[0x5cb010])<<" second="<<secondHeat);
            addHeat(r,c,rt);
        }
