// Morebs 2026-12-25 | Double Impact co-op maintenance | GPL-3.0
// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
namespace localmenu {
struct Combo { int32_t id[6]; int8_t lv[6]; uint8_t pad[2]; int32_t max; };
using Deck=std::array<Combo,6>;
static_assert(sizeof(Deck)==216);

struct Controls { bool open=false,release=false,automatic=false,resume=false; unsigned prev=0,held=0,edge=0; };
std::mutex guard;
Controls controls[2];
// Keep a missing pad neutral even if keyboard bindings keep its port alive.
// Only the window thread samples these edges. The menu lock guards resets.
struct LinkState {
    bool armed=false,lost=false;
    unsigned neutral=0;
    void sample(bool present,bool playable,ghcoop::Pad &pad,Controls &m){
        if(present)armed=true;
        else if(armed){armed=false;lost=true;neutral=0;}
        if(!lost)return;
        auto centered=[](int axis){return axis>=92 && axis<=164;};
        bool idle=present && pad.connected && !pad.buttons && centered(pad.leftX) &&
                  centered(pad.leftY) && centered(pad.rightX) && centered(pad.rightY);
        neutral=idle?neutral+1:0;
        if(!playable){if(neutral>=3)lost=false;return;}
        if(!m.open){m.open=true;m.automatic=true;}
        m.resume=false;m.release=false;m.edge=m.held=m.prev=0;
        if(neutral>=3){lost=false;m.resume=m.automatic;}
        pad={};pad.connected=true;
    }
} linkState[2];
bool active=false,inScene=false;
void titleHint(unsigned side,unsigned state){
    if(side<2)duoskin::pauseHint[side]=state;
#ifdef _WIN32
    using Hint=void(__cdecl *)(unsigned,unsigned);
    static auto send=reinterpret_cast<Hint>(GetProcAddress(GetModuleHandleW(L"pcsx2gs.dll"),"di_pause_title"));
    if(send)send(side,state);
#endif
}
struct Page{
    uint8_t bytes[0xf20]{};
    bool up=false,hasCamera=false,askTitle=false;
    uint8_t cameraPose[0x54]{};
    unsigned prev=0,repeat=0,pending=0;
} page[2];
// Preserve the addresses referenced by outstanding DMA packets. A heap
// copied over the other page can silently replace its pending texture data.
constexpr unsigned fileBytes=0xb0000;
uint32_t files[2]{};
uint32_t menuFiles(uint8_t *r,unsigned i,bool opening){
    auto &ptr=files[i];
    if(!ptr || xram_heap::blockRoom(r,ptr)<fileBytes || rd32(r,ptr-12)!=0x4346494cu){
        ptr=xram_heap::alloc(r,fileBytes,128,0x4346494cu);
        opening=true;
    }
    if(ptr && opening){
        // Arena_reset (2a94f0), with the native Heap C descriptor.
        std::memset(r+ptr,0,0x20);
        wr32(r,ptr,0x754230);wr32(r,ptr+12,fileBytes-32);wr32(r,ptr+16,32);
    }
    return ptr;
}
// cIDBase allocates sprites in a LIFO arena. Each menu needs its own
// stack, since the first player to open can also be the first to close.
constexpr unsigned arenaBytes=0x1b550;
uint32_t arenas[2]{};
uint32_t menuArena(uint8_t *r,int side,bool opening){
    auto &ptr=arenas[side];
    if(!ptr || xram_heap::blockRoom(r,ptr)<arenaBytes || rd32(r,ptr-0xc)!=0x434f4f50u){
        ptr=xram_heap::alloc(r,arenaBytes,16,0x434f4f50u);
        opening=true;
    }
    if(ptr && opening)std::memset(r+ptr,0,arenaBytes);
    return ptr;
}

uint32_t owner=0,manager=0;
Deck second{};
std::string sessionDeck(){
    auto dir=std::getenv("KAMITE_MC_DIR");
    return std::string(dir?dir:"logs")+"/selected.deck";
}
bool deckReady=false;
GuestFunction update=nullptr,render=nullptr;
unsigned stopped=0;
constexpr unsigned stopMask=0xf8012000;
std::atomic<unsigned> testWheelTick{};
std::atomic<unsigned> naturalPads[2]{};
void poll(ghcoop::Pad &a,ghcoop::Pad &b){
    for(int i=0;i<2;i++)if(auto bits=naturalPads[i].load()){
        auto &pad=i?b:a;
        pad.connected=true;
        pad.buttons|=bits&65535u;
        pad.leftX=(bits>>16)&255;
        pad.leftY=bits>>24;
    }
    if(auto n=testWheelTick.load()){
        a.connected=true;
        if(n>=73 && n<83)a.buttons|=0x800;
        if(n>=185 && n<195)a.buttons|=0x4000;
    }
    std::lock_guard lock(guard);
    // The retail confirm loop runs while both actors are stopped.
    sampleReadingButtons(b.connected?b.buttons:0);
    static unsigned previousStart=0;
    unsigned now=((a.connected && (a.buttons&8u))?1u:0u)|((b.connected && (b.buttons&8u))?2u:0u);
    if(now&~previousStart)++ghview::startPress;
    previousStart=now;
    if(active)for(int i=0;i<2;i++)
        linkState[i].sample(ghcoop::physicalPad[i].load(),!inScene,i?b:a,controls[i]);
    if(inScene){
        for(int i=0;i<2;i++)controls[i].prev=(i?b:a).buttons&8u;
        if(b.connected && (b.buttons&8u)){a.buttons|=8u;a.connected=true;}
        return;
    }
    if(!active){
        for(int i=0;i<2;i++)controls[i].prev=(i?b:a).buttons&8u;
        return;
    }
    for(int i=0;i<2;i++){
        auto &pad=i?b:a;
        auto &m=controls[i];
        unsigned keys=pad.connected?pad.buttons:0;
        if(m.open){
            // No synthetic START on loss: it would close the paused page.
            if(pad.leftX<50)keys|=128;
            if(pad.leftX>206)keys|=32;
            if(pad.leftY<50)keys|=16;
            if(pad.leftY>206)keys|=64;
        }
        unsigned edge=keys&~m.prev;m.prev=keys;
        if(!m.open && !m.release && (edge&8)){m.open=true;edge=0;}
        if(m.automatic)keys=edge=0;
        if(m.open){m.held=keys;m.edge|=edge;}
        if(m.open||m.release){
            bool on=pad.connected;pad={};pad.connected=on;
            if(!keys)m.release=false;
        }
    }
}
// The native Techniques page animates the current Gene in place. Maintain
// a private actor image and articulated pose for each page. All guest
// pointers keep their original addresses during a local call.
struct Pose {
    uint32_t who=0,base=0;
    // Costume packs may append parts (Olivia's hair and dress). Traverse
    // cModel's original linked list instead of assuming Gene's allocation.
    static constexpr unsigned stride=0x230,limit=128;
    uint32_t parts[limit]{};
    unsigned count=0;
    uint8_t body[0x1690],bones[limit*stride];
    bool capture(uint8_t *r,uint32_t a){
        who=0;
        if(!isGene(r,a)||!inRam(a,sizeof body))return false;
        count=r[a+0x2b4];
        if(!count || count>limit)return false;
        auto part=base=rd32(r,a+0x144);
        for(unsigned j=0;j<count;++j){
            if(!inRam(part,stride))return false;
            parts[j]=part;
            std::memcpy(bones+j*stride,r+part,stride);
            part=rd32(r,part+0x144);
        }
        who=a;
        std::memcpy(body,r+a,sizeof body);
        return true;
    }
    bool matches(uint8_t *r,uint32_t a)const{
        if(!a || who!=a || r[a+0x2b4]!=count)return false;
        auto part=rd32(r,a+0x144);
        for(unsigned j=0;j<count;++j){
            if(part!=parts[j])return false;
            part=rd32(r,part+0x144);
        }
        return true;
    }
    void install(uint8_t *r)const{
        std::memcpy(r+who,body,sizeof body);
        for(unsigned j=0;j<count;++j)std::memcpy(r+parts[j],bones+j*stride,stride);
    }
} poses[2],world;
GuestFunction preview=nullptr;

bool shopList(uint8_t *r){
    auto sub=rd32(r,0x3bd930);
    return sub && inRam(sub,0xf20) && rd32(r,sub+0x48)==7 &&
        r[sub+0xc9a]==3 && rd32(r,sub+0xe18)==duo.one && pairReady(r);
}
struct Protection {
    uint32_t who=0,previous=0;
    float start[3]{};
    uint8_t heat[sizeof companion.pool.heat]{};
    uint32_t activeFlags=0,room=0;
    bool frozen=false;
    void set(uint8_t *r,uint32_t a,bool on){
        // The other fighter can trigger global heat callbacks while this
        // player's tick is paused. Restore only this player's bank and flags.
        auto bank=[&](uint32_t actor){return ((actor==duo.two)==secondHeat)?r+0x5cb000:companion.pool.heat;};
        if(frozen && who && who==a && isGene(r,who) && room==rd16(r,0x747a50) &&
           pairReady(r) && companion.ready && !ghview::script(rd32(r,0x747a84))){
            std::memcpy(bank(who)+4,heat+4,sizeof heat-4);
            wr32(r,who+0x15f4,(rd32(r,who+0x15f4)&~0x30u)|activeFlags);
        }
        if(who && (who!=a||!on)){
            frozen=false;
            if(isGene(r,who)&&rdf(r,who+0x54c)>9000.f)wr32(r,who+0x54c,previous);
            who=0;
        }
        if(on && isGene(r,a)){
            if(!who){
                who=a;previous=rd32(r,a+0x54c);
                room=rd16(r,0x747a50);
                frozen=pairReady(r)&&companion.ready;
                if(frozen){
                    std::memcpy(heat,bank(a),sizeof heat);
                    activeFlags=rd32(r,a+0x15f4)&0x30u;
                }
                std::memcpy(start,r+a+0xb0,12);
            }
            wrf(r,a+0x54c,9999.f);
        }
    }
} protectedActor[2];
unsigned tick=0;
bool test(){return std::getenv("GHR_DUO_TEST")&&std::getenv("GHR_TEST_MENUS");}
void sync(uint8_t *r){
    if(ghview::hiddenLayers){
        wr32(r,0x747a80,rd32(r,0x747a80)&~ghview::hiddenLayers);
        ghview::hiddenLayers=0;
    }
    auto save=rd32(r,0x569b70),sub=rd32(r,0x3bd930);
    bool valid=pairReady(r)&&inRam(save,0x288)&&inRam(sub,sizeof(Page))&&ghview::enabled();
    if(valid)reels.sync(r,save);
    // Menu interception must yield START to retail event/movie skip.
    // Keep the deck and the other player's resources across the transition.
    bool cinema=ghview::cannonGame || ghview::script(rd32(r,0x747a84)) || (valid && r[duo.one+0x2f4]==6);
    {
        std::lock_guard lock(guard);
        if(cinema!=inScene){
            inScene=cinema;
            if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Scene input "<<cinema<<" room="<<std::hex<<rd16(r,0x747a50)<<" flags="<<rd32(r,0x747a84));
            for(int i=0;i<2;i++){
                auto held=controls[i].prev&8u;
                controls[i]={};controls[i].prev=held;
                titleHint(i,0);page[i]={};ghview::paused[i]=false;ghview::techniques[i]={};
            }
            duo.reelPress=duo.reelUntil=duo.previous=duo.axis=0;
            std::memset(duo.keys,0,sizeof duo.keys);
            if(!cinema)ghcoop::inputs.consume();
        }
    }
    for(unsigned i=0;i<2;i++)protectedActor[i].set(r,i?duo.two:duo.one,valid&&owner==duo.two&&manager==sub&&page[i].up);
    if(stopped){wr32(r,0x747a78,rd32(r,0x747a78)&~stopped);stopped=0;}
    if(!valid||owner!=duo.two||manager!=sub){
        std::lock_guard lock(guard);
        if(!valid)for(auto &link:linkState)link={};
        active=false;owner=0;tick=0;ghview::techniques[0]=ghview::techniques[1]={};
        for(int i=0;i<2;i++){auto held=controls[i].prev&8u;controls[i]={};controls[i].prev=held;titleHint(i,0);page[i]={};ghview::paused[i]=false;}
        if(!valid)return;
        owner=duo.two;manager=sub;active=true;
        if(!deckReady)std::memcpy(&second,r+save+0x1b0,sizeof(second));
        static bool loaded=false;
        if(!loaded && std::getenv("GHR_PAIR")){
            loaded=true;
            Deck data{};
            if(std::ifstream(sessionDeck(),std::ios::binary).read((char*)&data,sizeof data))second=data;
        }
        deckReady=true;
        if(std::getenv("GHR_TEST_DEFEAT"))KM_INFO(Game,"Deck bind P2="<<second[0].id[0]<<" P1="<<rd32(r,save+0x1b0));
        ghcoop::menuInput.store(test()?nullptr:&poll);
    }
    if(cinema)return;
    ++tick;
    if(test()){
        ghcoop::Pad a{},b{};a.connected=b.connected=true;
        if(std::getenv("KAMITE_HEADLESS") && std::getenv("GHR_TEST_PERSONAL_REELS")){
            if(tick==80 || tick==620)a.buttons=b.buttons=8;
            if(tick==140)a.buttons=b.buttons=64;
            if(tick==200)a.buttons=b.buttons=0x4000;
            if(tick==280 || tick==420)b.buttons=0x4000;
            if(tick==330 || tick==370)b.buttons=64;
            if(tick==510)b.buttons=0x2000;
        }else if(std::getenv("GHR_TEST_MIXED")){
            auto phase=tick%490;
            auto &tech=(tick/490)%2?a:b;
            auto &other=(tick/490)%2?b:a;
            if(phase==80||phase==430)tech.buttons=8;
            if(phase==125)tech.buttons=0x4000;
            if(phase==170||phase==395)other.buttons=8;
            if(phase==230 || (phase==250 && (tick/490)%4>=2))other.buttons=64;
            if(phase==280)other.buttons=0x4000;
            if(phase==310)tech.buttons=64;
        }else if(std::getenv("GHR_TEST_PREVIEW")){
            auto phase=tick%900;
            if(phase==190||phase==640)b.buttons=8;
            if(phase==400||phase==820)a.buttons=8;
            if(phase==235)b.buttons=0x4000;
            if(phase==450)a.buttons=0x4000;
            if(phase==335||phase==520||phase==590)a.buttons=b.buttons=64;
        }else if(std::getenv("GHR_TEST_PAGES")){
            auto phase=tick<300?239:(tick-300)%240;
            if(phase==20 || phase==190)a.buttons=b.buttons=8;
            if(phase==185 && (tick/240)%2){b.buttons=8;}
            if(phase==190 && (tick/240)%2)b.buttons=0;
            if(phase==48 || phase==54 || phase==110)a.buttons=0x800;
            if(phase==48 || phase==112)b.buttons=0x800;
            if(phase==174)a.buttons=b.buttons=0x400;
        }else{
            if(tick==55||tick==610)b.buttons=8;
            if(tick==155)b.buttons=0x4000;
            if(tick==245)b.buttons=64;
            if(tick==690||tick==850)a.buttons=b.buttons=8;
            if(tick==330||tick==465)a.buttons=8;
            if(tick==420)b.buttons=0x2000;
            if(tick>870){
                auto phase=(tick-871)%180;
                if(phase==0||phase==136)a.buttons=b.buttons=8;
                if(phase==36)a.buttons=0x4000;
                if(phase==60)b.buttons=0x4000;
                if(phase==96)a.buttons=b.buttons=0x2000;
            }
        }
        poll(a,b);
    }
    if(page[0].up&&page[1].up){
        auto flags=rd32(r,0x747a78);
        stopped=stopMask&~flags;
        wr32(r,0x747a78,flags|stopMask);
    }
}
uint64_t commands(uint8_t *r,unsigned raw){
    uint64_t bits=0;
    for(int i=0;i<64;i++)if(rd32(r,0x3c3d50+4*i)&raw)bits|=1ull<<i;
    return bits;
}
GuestFunction afterMove=nullptr;
std::function<void()> finishDraw,finish;
void previewPass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
    // Closing the preview must not reset the fighter or its active attack.
    if((finish||finishDraw) && c->pc==0x10b888 && !GPR_U32(c,5)){
        if(test()&&tick%30<2)KM_INFO(Game,"MENU preview bypass "<<std::hex<<GPR_U32(c,31));
        SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return;
    }
    preview(r,c,rt);
}

bool drawPose(uint8_t *r,R5900Context *c,PS2Runtime *rt,GuestFunction fn){
    const auto i=ghview::side;
    auto &p=poses[i];
    auto a=GPR_U32(c,4);
    // The retail shop owns one preview actor and one model submission.
    // Leave its transform, motion, depth and render buffers entirely native.
    if(shopList(r)){
        if(a==duo.two){
            SET_GPR_U32(c,2,0);c->pc=GPR_U32(c,31);return true;
        }
        fn(r,c,rt);
        if(std::getenv("GHR_TEST_SHOP_PAIR") && std::getenv("KAMITE_HEADLESS") && tick%15==0)
            KM_INFO(Game,"Shop native pose="<<rd32(r,a+0x428)<<" frame="<<rdf(r,a+0x41c)<<" opacity="<<rdf(r,a+0x24c)<<","<<int(r[a+0x2b7]));
        return true;
    }
    if(!ghview::techniques[i].on||!p.matches(r,a))return false;
    // Only the pose is exchanged here. Keep packet buffers, visibility
    // flags and collision objects owned by the world.
    static uint8_t bones[sizeof p.bones],matrix[0x140];
    std::memcpy(matrix,r+a,sizeof matrix);
    for(unsigned j=0;j<p.count;++j){
        std::memcpy(bones+j*Pose::stride,r+p.parts[j],Pose::stride);
        std::memcpy(r+p.parts[j],p.bones+j*Pose::stride,Pose::stride);
    }
    std::memcpy(r+a,p.body,sizeof matrix);
    auto restore=[&]{
        for(unsigned j=0;j<p.count;++j)std::memcpy(r+p.parts[j],bones+j*Pose::stride,Pose::stride);
        std::memcpy(r+a,matrix,sizeof matrix);
    };
    try{fn(r,c,rt);}catch(...){restore();throw;}
    restore();
    if(test()&&tick%30<2)KM_INFO(Game,"Preview draw side="<<i<<" tick="<<tick);
    return true;
}
void complete(uint8_t *r,R5900Context *c,PS2Runtime *rt){
    if(finish && c->pc==0x30f228 && GPR_U32(c,31)==0x30efd8){
        auto done=std::move(finish);finish=nullptr;done();
    }
    afterMove(r,c,rt);
}
void run(uint8_t *r,R5900Context *c,PS2Runtime *rt,int side,bool draw){
    auto &p=page[side];
    Controls input;
    {
        std::lock_guard lock(guard);
        input=controls[side];
        if(!draw)controls[side].edge=0;
    }
    if(!input.open || (draw&&!p.up))return (draw?render:update)(r,c,rt);
    const auto save=rd32(r,0x569b70),actor=side?duo.two:duo.one;
    if(!inRam(save,0x288)||!isGene(r,actor))return (draw?render:update)(r,c,rt);
    const auto heap=rd32(r,0x754230);
    const auto localFiles=rd32(r,0x754234)==fileBytes?menuFiles(r,side,!p.up):0;
    if(localFiles)wr32(r,0x754230,localFiles);
    const auto table=rd32(r,0x3c2384);
    const auto worldIds=inRam(table,4)?rd32(r,table):0;
    const auto arena=inRam(worldIds,arenaBytes)?menuArena(r,side,!p.up):0;
    if(arena){
        if(!p.up)std::memcpy(r+arena,r+worldIds,0x100);
        wr32(r,table,arena);
    }
    auto sub=manager;
    // The native preview switches a global camera and resets the fighter's rotation.
    // Retain its framing for this view only.
    constexpr unsigned camera=0x463050,previewCamera=camera+0xc90;
    const auto current=rd32(r,0x5caff0),previous=rd32(r,camera+0xff0),
        camMode=rd32(r,camera+0x1028),prevMode=rd32(r,camera+0x102c),action=rd32(r,actor+0x2c0);
    // Independent native preview transforms. Never leak a menu camera into
    // the other viewport or leave the world looking at the preview model.
    static uint8_t oldCameraPose[sizeof p.cameraPose];
    std::memcpy(oldCameraPose,r+previewCamera+0x200,sizeof oldCameraPose);
    if(p.hasCamera && p.up && ghview::techniques[side].on)
        std::memcpy(r+previewCamera+0x200,p.cameraPose,sizeof p.cameraPose);
    static uint8_t rotation[12];
    std::memcpy(rotation,r+actor+0x100,sizeof rotation);
    static uint8_t fade[0x30],original[sizeof p.bytes],flags[16],buttons[16],cmd[0x40];
    std::memcpy(fade,r+0x747470,sizeof fade);
    // Local transitions do not drive the shared full-screen fade. Signal its
    // completion to this page on its next update, preserving the world fade.
    r[0x74748c]=(p.bytes[0x50]==4)?0:4;
    std::memcpy(original,r+sub,sizeof original);
    std::memcpy(flags,r+0x747a78,sizeof flags);
    std::memcpy(buttons,r+padBase,sizeof buttons);
    std::memcpy(cmd,r+padBase+0x190,sizeof cmd);
    auto gene=rd32(r,genePtr),inv=rd32(r,actor+0x54c),hp=rd32(r,save+0x84);
    const auto mode=rd32(r,actor+0x2f4),motion=rd32(r,actor+0x420),plFlags=rd32(r,actor+0x15f4);
    static Deck main{};
    ReelChoices::Slots previousReels{};
    const bool swappedReels=side && reels.enter(r,save,previousReels);
    if(side){
        std::memcpy(&main,r+save+0x1b0,sizeof main);
        std::memcpy(r+save+0x1b0,&second,sizeof second);
        wr32(r,save+0x84,rd16(r,actor+0x54a));
        wr32(r,genePtr,actor);
    }
    if(p.up){
        std::memcpy(r+sub,p.bytes,sizeof p.bytes);
        wr32(r,0x747a78,rd32(r,0x747a78)|0xf8040000);
        wr32(r,0x747a80,rd32(r,0x747a80)|0x02000000);
        wr32(r,0x747a84,rd32(r,0x747a84)|0x08000000);
    }
    // Triangle opens a confirmation in this player's pause layer. A fresh
    // confirm requests the same title reset as the retail options screen.
    bool toTitle=false;
    if(!draw){
        const bool ready=p.up && rd32(r,sub+0x48)==0 && rd16(r,sub+0x50)==5 &&
            !r[sub+0xbb] && r[sub+0x300]==r[sub+0x301] && !input.automatic && !input.resume;
        if(!ready)p.askTitle=false;
        else if(p.askTitle || (input.edge&0x1000u)){
            if(!p.askTitle)p.askTitle=true;
            else if(input.edge&(0x1000u|8u|0x2000u))p.askTitle=false;
            else if(input.edge&0x4000u){p.askTitle=false;toTitle=true;}
            if(test() && input.edge)KM_INFO(Game,"Title prompt side="<<side<<" ask="<<p.askTitle<<" confirm="<<toTitle);
            input.edge=input.held=p.pending=0;
        }
        titleHint(side,ready&&!toTitle?(p.askTitle?2:1):0);
    }
    // A status leaflet is still using the previous texture until its
    // transition has finished. Defer navigation and close per player.
    if(p.up && rd32(r,sub+0x48)==0 && rd16(r,sub+0x50)==5){
        const bool changing=r[sub+0xbb]!=0 || r[sub+0x300]!=r[sub+0x301];
        // Issue Start on the game thread only after the native page is ready.
        if(!draw && input.resume && !changing){
            input.edge=input.held=8;
            std::lock_guard lock(guard);
            controls[side].resume=false;
        }
        if(changing){
            if(!draw && input.edge){
                constexpr unsigned exit=8|0x2000;
                if(!(p.pending&exit))p.pending=(input.edge&exit)?(input.edge&exit):input.edge;
            }
            input.edge=input.held=0;
        }else if(!draw && p.pending){
            if(!(input.edge&(8|0x2000)))input.edge=p.pending;
            p.pending=0;
        }
        if(input.edge&(8|0x2000))input.edge&=~0xc00u;
    }
    const bool isolate=world.capture(r,actor);
    if(test() && !isolate && tick%30<2)KM_INFO(Game,"Pose rejected side="<<side<<" count="<<int(r[actor+0x2b4])<<" base="<<std::hex<<rd32(r,actor+0x144));
    if(isolate && ghview::techniques[side].on && poses[side].matches(r,actor))poses[side].install(r);
    auto swap=[](unsigned v){return ((v&255)<<8)|(v>>8);};
    auto held=swap(input.held),edge=swap(input.edge);
    wr32(r,padBase,held);wr32(r,padBase+4,p.prev);
    wr32(r,padBase+8,edge);wr32(r,padBase+12,p.prev&~held);
    if(!draw){
        if(p.prev!=held)p.repeat=0;else ++p.repeat;
        p.prev=held;
    }
    auto repeat=edge|((p.repeat>=24&&p.repeat%6==0)?held&0xf000:0);
    uint64_t keys[]={commands(r,held),commands(r,held),commands(r,edge),0,commands(r,repeat),0,0,0};
    std::memcpy(r+padBase+0x190,keys,sizeof keys);
    auto call=[&](uint32_t addr,GuestFunction fn,uint32_t self=0,uint32_t arg=0){
        auto cpu=*c;cpu.pc=addr;
        SET_GPR_U32((&cpu),4,(self?self:sub));
        for(int j=5;j<8;j++)SET_GPR_U32((&cpu),j,0);
        SET_GPR_U32((&cpu),5,arg);
        rt->eeScheduler().beginHostCall();
        try{fn(r,&cpu,rt);}catch(...){rt->eeScheduler().endHostCall();throw;}
        rt->eeScheduler().endHostCall();
        if(test()&&cpu.pc!=GPR_U32(c,31)&&tick%30==0)KM_INFO(Game,"PAGE unwind "<<std::hex<<addr<<" pc="<<cpu.pc);
    };
    if(!draw && isolate && ghview::techniques[side].on && r[actor+0x2f4]==5){
        // Advance the original preview state and rebuild the skeleton, without
        // running combat, collision, input or root movement for the preview.
        // Each viewport updates every other field. Run both halves of the
        // animation locally so neither preview misses the motion event tick.
        {
            constexpr auto count=kamite::game::GameWork::address(kamite::game::GameWork::kFrameCount);
            struct RestoreCounter {
                uint8_t *ram; uint32_t addr,value;
                ~RestoreCounter(){wr32(ram,addr,value);}
            } saved{r,count,rd32(r,count)};
            auto start=saved.value-kamite::game::rate::subStep(r);
            for(unsigned j=0;j<kamite::game::rate::k();++j){
                wr32(r,count,start+j);
                call(0x10b780,rt->lookupFunction(0x10b780),actor);
            }
        }
        for(auto address:{0x149eb8u,0x152a20u,0x14a038u}){
            bool bind=address==0x152a20;
            call(address,rt->lookupFunction(address),bind?actor+0x448:actor,bind?actor:0);
        }
    }
    // The Techniques backdrop (0x16de28) resolves texture bank 5, item 3
    // independently of the UI sprites. Scope it to this page until draw returns.
    const auto banks=rd32(r,0x3c2388);
    const auto slot=inRam(banks,48)?banks+44:0;
    const auto beforeBank=slot?rd32(r,slot):0;
    uint32_t boundBank=0;
    if(draw && slot && rd32(r,sub+0x48)==1 && rd16(r,sub+0x50)==5){
        auto file=rd32(r,sub+0x360);
        if(inRam(file,0x1d050) && rd32(r,file)==2 && rd32(r,file+8)==0x18770){
            auto textures=file+0x18770;
            if(rd32(r,textures)==5 && rd32(r,textures+12)==0x48b0){
                boundBank=textures;
                wr32(r,slot,boundBank);
            }
        }
        if(test() && tick%30<2)KM_INFO(Game,"Tech bank side="<<side<<" file="<<std::hex<<file<<" head="<<rd32(r,file)<<","<<rd32(r,file+8)<<" old="<<beforeBank<<" new="<<boundBank<<" heap="<<localFiles);
    }
    auto restore=[=](){
        if(swappedReels)reels.leave(r,save,previousReels,!draw);
        if(boundBank)wr32(r,slot,beforeBank);
        if(isolate)world.install(r);
        std::memcpy(r+previewCamera+0x200,oldCameraPose,sizeof oldCameraPose);
        if(localFiles)wr32(r,0x754230,heap);
        if(arena){
            wr32(r,table,worldIds);
        }
        std::memcpy(r+0x747470,fade,sizeof fade);
        std::memcpy(r+sub,original,sizeof original);
        std::memcpy(r+0x747a78,flags,sizeof flags);
        std::memcpy(r+padBase,buttons,sizeof buttons);
        std::memcpy(r+padBase+0x190,cmd,sizeof cmd);
        wr32(r,0x5caff0,current);wr32(r,camera+0xff0,previous);
        wr32(r,camera+0x1028,camMode);wr32(r,camera+0x102c,prevMode);
        wr32(r,actor+0x2c0,action);
        std::memcpy(r+actor+0x100,rotation,sizeof rotation);
        wr32(r,genePtr,gene);wr32(r,actor+0x54c,inv);
        // Technique selection also writes the preview phase directly.
        wr32(r,actor+0x2f4,mode);wr32(r,actor+0x420,motion);wr32(r,actor+0x15f4,plFlags);
        if(side){
            auto before=second;
            std::memcpy(&second,r+save+0x1b0,sizeof second);
            if(std::getenv("GHR_PAIR") && std::memcmp(&before,&second,sizeof second))
                std::ofstream(sessionDeck(),std::ios::binary).write((const char*)&second,sizeof second);
            std::memcpy(r+save+0x1b0,&main,sizeof main);wr32(r,save+0x84,hp);
        }
    };
    auto done=[=,&p](){
        // State 20 waits for the solo preview animation to finish (0x160704).
        // The preview is isolated here. A combat move can never advance while
        // both players are paused, so continue to the native page init directly.
        if(!draw && rd16(r,sub+0x50)==20)wr16(r,sub+0x50,2);
        auto state=rd16(r,sub+0x50);auto kind=rd32(r,sub+0x48);
        if(test() && !draw && kind==2 && (edge||tick%60<2))
            KM_INFO(Game,"Personal reel P"<<side+1<<" t="<<tick<<" list="<<std::hex<<rd32(r,save+0x98)<<" unlocked="<<rd32(r,save+0x130)<<" live="<<reels.inside);
        if(test() && (edge||tick%60<2||!p.up||state==0||state!=p.bytes[0x50]))
            KM_INFO(Game,"NATIVE PAUSE t="<<tick<<" p="<<side<<" draw="<<draw<<" view="<<ghview::side<<" kind="<<int(kind)<<" state="<<state<<" keys="<<std::hex<<keys[2]<<" both="<<(page[0].up&&page[1].up)<<" cursor="<<int(r[sub+0x310+0x25c]));
        // At 60 fps the two menus run on opposite fields. The native
        // half-rate patch at 165DC4 skips every tick for one of them.
        // Advance once per actual local update if that patch skipped it.
        if(!draw && kind==0 && state==5 && p.bytes[0x303] &&
           r[sub+0x303]==p.bytes[0x303] && r[sub+0x300]==p.bytes[0x300])
            --r[sub+0x303];
        if(test()&&kind==0&&state==5&&!draw&&(edge||tick%12<2))
            KM_INFO(Game,"Leaf t="<<tick<<" p="<<side<<" page="<<int(r[sub+0x300])<<" loaded="<<int(r[sub+0x301])<<" max="<<int(r[sub+0x304])<<" step="<<int(r[sub+0xbb])<<" timer="<<int(r[sub+0x303])<<" file="<<std::hex<<rd32(r,sub+0x2f8)<<" sprite="<<rd32(r,sub+0x128));
        auto &view=ghview::techniques[side];
        view.on=kind==1 && state>=3 && state<=7;
        if(!view.on){view={};p.hasCamera=false;poses[side].who=0;}
        if(view.on && rd32(r,0x5caff0)==previewCamera){
            std::memcpy(p.cameraPose,r+previewCamera+0x200,sizeof p.cameraPose);
            p.hasCamera=true;
            auto pos=rd32(r,actor+0xf0);
            if(inRam(pos,12)){
                for(int k=0;k<3;k++){
                    float x,t,e;
                    std::memcpy(&x,r+pos+k*4,4);
                    std::memcpy(&t,r+previewCamera+0x200+k*4,4);
                    std::memcpy(&e,r+previewCamera+0x210+k*4,4);
                    view.target[k]=t-x;view.eye[k]=e-x;
                }
                std::memcpy(&view.fov,r+previewCamera+0x250,4);
                if(test())KM_INFO(Game,"Technique camera side="<<side<<" t="<<tick<<" eye="<<view.eye[0]<<","<<view.eye[2]<<" fov="<<view.fov);
            }
        }
        if(test()&&draw&&state==5&&tick%30<2)
            KM_INFO(Game,"Page data side="<<side<<" t="<<tick<<" kind="<<kind<<" file="<<std::hex<<rd32(r,sub+(kind==1?0x360:0xb0))<<" heap="<<rd32(r,rd32(r,0x754230)+0xc));
        if(view.on && isolate && !draw){
            poses[side].capture(r,actor);
            if(test()&&tick%20<2)KM_INFO(Game,"Pose t="<<tick<<" side="<<side<<" step="<<int(r[actor+0x2f6])<<" motion="<<rd32(r,actor+0x428)<<" frame="<<rdf(r,actor+0x41c)<<" parts="<<world.count<<" bone="<<rdf(r,world.parts[world.count>8?8:0]+0xb0));
        }
        std::memcpy(p.bytes,r+sub,sizeof p.bytes);
        p.up=state!=0;
        ghview::paused[side]=p.up;
        if(!p.up){
            std::lock_guard lock(guard);
            auto &m=controls[side];m.open=m.automatic=m.resume=false;m.release=true;m.edge=m.held=0;
            p={};view={};

        }
        restore();
        if(toTitle && !draw){
            std::lock_guard lock(guard);
            for(unsigned j=0;j<2;++j){
                titleHint(j,0);page[j]={};ghview::paused[j]=false;ghview::techniques[j]={};
                controls[j]={};controls[j].release=true;
                protectedActor[j].set(r,j?duo.two:duo.one,false);
            }
            wr32(r,0x747a78,rd32(r,0x747a78)&~stopped);stopped=0;
            wr32(r,0x747a24,rd32(r,0x747a24)|0x8000u);
            KM_INFO(Game,"Coop return to title by P"<<(side+1));
            return;
        }
        if(!p.up)titleHint(side,0);
        protectedActor[side].set(r,actor,p.up);
        if(test()&&!draw&&tick%60<2)KM_INFO(Game,"World side="<<side<<" t="<<tick<<" x="<<rdf(r,actor+0xb0)<<" z="<<rdf(r,actor+0xb8)<<" yaw="<<rdf(r,actor+0x104)<<" motion="<<rd32(r,actor+0x428)<<" frame="<<rdf(r,actor+0x41c)<<" guard="<<rdf(r,actor+0x54c));
    };
    if(draw){
        // Return through the hook even when the native menu yields mid-draw.
        finishDraw=done;
        SET_GPR_U32(c,31,0x160b90);
        render(r,c,rt);
        if(c->pc==0x160b90 && finishDraw){
            auto end=std::move(finishDraw);finishDraw=nullptr;end();
            SET_GPR_U32(c,31,0x15fc04);c->pc=0x15fc04;
        }
    }else{
        if(!p.up)call(0x160020,rt->lookupFunction(0x160020));
        finish=done;
        update(r,c,rt);
        if(c->pc==0x30efd0 && finish){
            auto end=std::move(finish);finish=nullptr;end();
        }
    }
}
template<bool draw> void pass(uint8_t *r,R5900Context *c,PS2Runtime *rt){
    auto orig=draw?render:update;
    if(draw&&finishDraw&&c->pc==0x160b90){
        auto end=std::move(finishDraw);finishDraw=nullptr;end();
        SET_GPR_U32(c,31,0x15fc04);c->pc=0x15fc04;return;
    }
    if(c->pc!=(draw?0x160b90:0x1601d8)||!owner||!pairReady(r)||manager!=GPR_U32(c,4)||rd16(r,manager+0x50))
        return orig(r,c,rt);
    if(!draw && stopped){wr32(r,0x747a78,rd32(r,0x747a78)&~stopped);stopped=0;}
    if(!ghview::script(rd32(r,0x747a84)) && !inScene){
        int i=ghview::side;
        if(draw&&page[i].up&&GPR_U32(c,31)==0x15fc04){run(r,c,rt,i,true);return;}
        else if(GPR_U32(c,31)==0x30efd0){
            bool open;
            {std::lock_guard lock(guard);open=controls[i].open;}
            if(open){run(r,c,rt,i,false);return;}
        }
    }
    orig(r,c,rt);
}
thread_local bool installed=false;
struct Scope {
    Deck old{};
    uint8_t *target=nullptr;
    Scope(uint8_t *r,bool p2){
        auto save=rd32(r,0x569b70);
        if(!installed&&p2&&owner&&owner==duo.two&&inRam(save,0x288)){
            target=r+save+0x1b0;installed=true;
            std::memcpy(&old,target,sizeof(old));std::memcpy(target,&second,sizeof(old));
        }
    }
    ~Scope(){if(target){std::memcpy(target,&old,sizeof(old));installed=false;}}
};
GuestFunction next=nullptr;
void combo(uint8_t *r,R5900Context *c,PS2Runtime *rt){
    Scope s(r,GPR_U32(c,4)==duo.two);
    next(r,c,rt);
}
}
