// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
        struct SplitCamera {
            float yaw{}, x{}, y{}, z{}, reach=1.f, finishMix{}, demonMix{}, back{}, aimX{},aimZ{},lift{},swingX{},swingZ{};
            bool valid=false;
        };
        SplitCamera eyes[2];
        struct JointShot { float eye[3]{},aim[3]{},mix=0,sign=0; } shot;
        uint32_t splitSerial=0;
        void notifyView(uint32_t serial,uint32_t life1,uint32_t life2){
            di_view::notify(serial);
        }
        // Try the current heading first. Test the lane at torso height,
        // both shoulder slots and the floor under them in a single room scan.
        void chooseJointLane(const uint8_t *r,float x,float y,float z,float &nx,float &nz){
            constexpr int count=12, stride=7;
            Segment rays[count*stride]{};
            bool blocked[count*stride]{};
            float ux[count],uz[count];
            for(int i=0;i<count;i++){
                float angle=(i%2?-1.f:1.f)*float((i+1)/2)*kPi/6.f;
                ux[i]=nx*std::cos(angle)-nz*std::sin(angle);
                uz[i]=nz*std::cos(angle)+nx*std::sin(angle);
                auto line=rays+i*stride;
                for(int j=0;j<stride;j++){
                    line[j].a[0]=x;line[j].a[1]=y+.75f;line[j].a[2]=z;
                }
                for(int j=0;j<3;j++){
                    float reach=10.f-j*3.5f;
                    line[j].d[0]=-ux[i]*reach;line[j].d[2]=-uz[i]*reach;
                }
                for(int j=0;j<2;j++){
                    float offset=j?.55f:-.55f;
                    float px=1.2f*ux[i]+offset*uz[i],pz=1.2f*uz[i]-offset*ux[i];
                    line[3+j].d[0]=px;line[3+j].d[2]=pz;
                    line[5+j].a[0]+=px;line[5+j].a[2]+=pz;line[5+j].d[1]=-1.25f;
                }
            }
            sightBlocked(r,rays,count*stride,blocked);
            for(int reach=0;reach<3;reach++)for(int i=0;i<count;i++){
                auto hit=blocked+i*stride;
                if(!hit[reach]&&!hit[3]&&!hit[4]&&hit[5]&&hit[6]){
                    nx=ux[i];nz=uz[i];
                    if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Joint lane "<<i<<" range="<<10.f-reach*3.5f);
                    return;
                }
            }
        }
        bool duoCamera(uint8_t *ram, uint32_t cam) {
            ghview::chooseLane=chooseJointLane;
            ghview::clearSplit=[](){notifyView(0,0,0);splitSerial=ghview::side=ghview::next=0;eyes[0]=eyes[1]={};};
            if(!ghview::enabled())return false;
            auto word=[&](uint32_t a){uint32_t v;std::memcpy(&v,ram+a,4);return v;};
            auto valid=[](uint32_t a){return a>=0x100000 && a<PS2_RDRAM_SIZE-0x2000;};
            const uint32_t actors[]={word(0x747a94),ghview::partner};
            auto stop=[]{
                shot={};
                if(ghview::flash)for(unsigned i=0;i<4;i++)ghview::flash(i/2,i%2,0,0,0);
                if(splitSerial){notifyView(0,0,0); splitSerial=ghview::side=ghview::next=0;eyes[0]=eyes[1]={};}
                return false;
            };
            // The demon close-up passes through the player who dealt the final blow.
            // Suppress only that shot's foreground player meshes, including the coat.
            const bool cannon=actors[1] && valid(actors[0]) && (ghview::cannonGame || ram[actors[0]+0x2f4]==6);
            // A native motion camera may become active before the event flags
            // settle. Never write either player's follow pose into its clip.
            const bool motionShot=cam==0x463580 && word(0x5caff0)==cam &&
                word(0x464078)==4 && valid(word(0x463924));
            const bool scripted=motionShot || rdHalf(ram,0x747a50)==0x23 || cannon || ghview::script(word(0x747a84));
            const bool closeup=actors[1] && scripted && (word(0x747a8c)&0x20000000u);
            struct Visibility {uint32_t actor=0,vt=0;};
            static Visibility held[4]{};
            for(unsigned i=0;i<4;i++){
                auto a=actors[i/2];
                if(!valid(a)||word(a+0x214)!=0x41d220)a=0;
                if(a && (i&1))a=word(a+0x68c);
                auto& v=held[i];
                const bool conceal=((cannon || (word(0x747a84)&0x60080000u)) && i>=2) || closeup || (!scripted && ghview::techniques[splitSerial%2].on && i/2!=splitSerial%2);
                if(v.actor && (!conceal || a!=v.actor)){
                    if(a==v.actor && word(a+0x214)==v.vt){
                        auto flags=word(a+0x250)&~2u;
                        std::memcpy(ram+a+0x250,&flags,4);
                    }
                    v={};
                }
                if(conceal && valid(a) && !(word(a+0x250)&2u)){
                    v={a,word(a+0x214)};
                    auto flags=word(a+0x250)|2u;
                    std::memcpy(ram+a+0x250,&flags,4);
                }
            }
            if(!actors[1] || scripted)return stop();
            if(!valid(cam)||(cam!=(g_playerCamera.load()&PS2_RAM_MASK) && steadyMs()-g_playerCameraMs.load()<50))return false;
            for(auto a:actors) if(!valid(a)||word(a+0x214)!=0x41d220||!valid(word(a+0xf0)))return stop();
            const auto side=splitSerial%2;
            ghview::side=side;ghview::next=1-side;
            for(unsigned i=0;i<2;i++){
                auto a=actors[i],pos=word(a+0xf0);
                auto& eye=eyes[i];
                const float x=loadFloat(ram,pos),y=loadFloat(ram,pos+4),z=loadFloat(ram,pos+8),yaw=loadFloat(ram,a+0x104);
                if(!std::isfinite(x+y+z+yaw))return stop();
                bool reel=(word(a+0x2f4)&0xffff)==0x2b00;
                float step=eye.valid?(reel?0.08f:0.19f):1.f;
                eye.x+=(x-eye.x)*step;eye.y+=(y-eye.y)*step;eye.z+=(z-eye.z)*step;
                if(!eye.valid)eye.yaw=yaw;
                else if(reel && !ghview::paused[i]){
                    auto em=ghview::wheelTarget[i];
                    auto posEnemy=valid(em)?word(em+0xf0):0;
                    float desired=yaw;
                    if(valid(posEnemy)){
                        float dx=loadFloat(ram,posEnemy)-x,dz=loadFloat(ram,posEnemy+8)-z;
                        if(dx*dx+dz*dz>.0025f)desired=std::atan2(dx,dz);
                    }
                    const float turn=std::remainder(desired-eye.yaw,2*kPi);
                    eye.yaw+=std::clamp(turn*.28f,-.22f,.22f);
                    if(std::getenv("GHR_DUO_TEST") && splitSerial%10==0)
                        KM_INFO(Game,"Wheel camera side="<<i<<" enemy="<<em<<" delta="<<turn<<" yaw="<<eye.yaw);
                }
                else if(!reel && !(word(a+0x15f4)&2)){
                    float delta=std::remainder(yaw-eye.yaw,2*kPi);
                    eye.yaw+=std::clamp(delta*.16f,-.075f,.075f);
                }
                bool ending=finishing(ram,a);
                eye.finishMix+=((ending?1.f:0.f)-eye.finishMix)*(ending?.12f:.08f);
                eye.back+=(((word(a+0x2f4)&255u)==1?1.f:0.f)-eye.back)*.12f;
                float ax=0,az=0;
                const auto foe=ending && valid(word(a+0x694))?word(a+0x694):word(a+0x640);
                const bool demon=valid(foe) && ghview::demonElvis(rdHalf(ram,0x747a50),word(foe+0x564));
                eye.demonMix+=((demon?1.f:0.f)-eye.demonMix)*.12f;
                if(ending && valid(foe) && valid(word(foe+0xf0))){
                    auto b=word(foe+0xf0);
                    ax=std::clamp((loadFloat(ram,b)-x)*.5f,-1.f,1.f);
                    az=std::clamp((loadFloat(ram,b+8)-z)*.5f,-1.f,1.f);
                }
                eye.aimX+=(ax-eye.aimX)*.17f;eye.aimZ+=(az-eye.aimZ)*.17f;
                eye.valid=true;
            }
            auto& e=eyes[side];
            float sx=std::sin(e.yaw),sz=std::cos(e.yaw);
            const float f=e.finishMix;
            const float closer=(di_view::vertical()?.65f:1.55f)*(1.f-f)*(1.f-e.demonMix);
            const float distance=4.16f-closer-.58f*f+.54f*e.back+1.45f*e.demonMix;
            const auto actor=actors[side];
            const bool finish=finishing(ram,actor);
            float target[]={e.x+sx*.74f*(1-f)+e.aimX,e.y+1.13f-.20f*f-.30f*e.back+.82f*e.demonMix,e.z+sz*.74f*(1-f)+e.aimZ};
            float origin[]={e.x-sx*distance+sz*.95f*f,e.y+2.02f+.16f*f+.48f*e.demonMix,e.z-sz*distance-sx*.95f*f};
            // Taller shoulder view for human Elvis only, before the collision sweep.
            if(duoskin::pick[side].load()==5){
                float t=1.f-f;
                origin[0]+=(sz*1.32f-sx*.70f)*t;
                origin[1]+=1.14f*t;
                origin[2]-=(sx*1.32f+sz*.70f)*t;
                target[0]+=(sx*.54f+sz*.22f)*t;
                target[1]+=.13f*t;
                target[2]+=(sz*.54f-sx*.22f)*t;
                if(std::getenv("GHR_DUO_TEST") && splitSerial%300<2)KM_INFO(Game,"Elvis view P"<<side+1);
            }
            // Large boss finishers attach the player above the feet. Use
            // a three-quarter view of the pair, keeping the striker in front.
            auto foe=word(actor+0x694);
            if(!valid(foe))foe=word(actor+0x640);
            auto room=rdHalf(ram,0x747a50);
            bool large=finish && (room==0x504 || room==0x602 || rdHalf(ram,actor+0x2f4)>=0x3f00 ||
                (valid(foe) && rdHalf(ram,foe+0x2fe)>=0x260 && rdHalf(ram,foe+0x2fe)<0x270));
            if(!large){e.lift=e.swingX=e.swingZ=0;}
            if(large){
                auto q=valid(foe) && valid(word(foe+0xf0))?word(foe+0xf0):word(actor+0xf0);
                // Elvis and Shannon lift the striker via skeletal animation.
                // Bone 4 is the head. Discard stale poses and smooth individual hits.
                auto part=word(actor+0x144);
                for(int j=0;j<4 && valid(part);j++)part=word(part+0x144);
                float lift=0;
                if(valid(part) && ram[actor+0x2b4]>=5){
                    float h=loadFloat(ram,part+0xb4)-e.y;
                    if(h>1.f && h<8.f)lift=std::clamp(h-1.65f,0.f,5.f);
                }
                e.lift+=(lift-e.lift)*.18f;
                float dx=loadFloat(ram,q)-e.x,dz=loadFloat(ram,q+8)-e.z;
                float span=std::hypot(dx,dz);
                if(span<7.f){
                    float nx=span>.35f?dx/span:sx,nz=span>.35f?dz/span:sz;
                    float reach=4.8f+.35f*span+.58f*e.lift+1.65f*e.demonMix;
                    float aim[]={e.x+dx*.38f,e.y+1.78f+.60f*e.lift+.83f*e.demonMix,e.z+dz*.38f};
                    if(!e.swingX && !e.swingZ){
                        Segment candidates[2]{};bool blocked[2]{};
                        for(int j=0;j<2;j++){
                            std::memcpy(candidates[j].a,aim,12);
                            auto hand=j?-1.f:1.f;
                            candidates[j].d[0]=hand*nz*reach-nx*2.5f;
                            candidates[j].d[1]=1.2f;
                            candidates[j].d[2]=-hand*nx*reach-nz*2.5f;
                        }
                        sightBlocked(ram,candidates,2,blocked);
                        auto hand=(blocked[side] && !blocked[!side])?!side:side;
                        e.swingX=candidates[hand].d[0];e.swingZ=candidates[hand].d[2];
                    }
                    float scale=1.f+.10f*e.lift;
                    float eye[]={e.x+e.swingX*scale,e.y+2.85f+.75f*e.lift,e.z+e.swingZ*scale};
                    for(int k=0;k<3;k++){
                        target[k]+=(aim[k]-target[k])*f;
                        origin[k]+=(eye[k]-origin[k])*f;
                    }
                }
            }
            // A grab can move the whole skeleton away from its floor root.
            // Focus the captive's actual head, even above the usual boss framing.
            bool captive=false;
            if(ram[actor+0x2f4]==1 && ram[actor+0x2b4]>=5){
                auto head=word(actor+0x144);
                for(int n=0;n<4 && valid(head);n++)head=word(head+0x144);
                if(valid(head)){
                    float x=loadFloat(ram,head+0xb0),y=loadFloat(ram,head+0xb4),z=loadFloat(ram,head+0xb8);
                    float h=y-loadFloat(ram,word(actor+0xf0)+4);
                    if((ghview::escaping[side] || h>2.15f || y-e.y>2.35f) &&
                       std::isfinite(x+y+z) && std::abs(h)<36.f && std::hypot(x-e.x,z-e.z)<18.f){
                        captive=true;
                        target[0]=x;target[1]=y-.38f;target[2]=z;
                        float away=5.f+std::min(3.f,std::max(0.f,h-1.6f)*.35f);
                        float sign=side?-1.f:1.f;
                        origin[0]=x+sign*sz*away-sx*2.f;
                        origin[1]=target[1]+.7f;
                        origin[2]=z-sign*sx*away-sz*2.f;
                    }
                }
            }
            auto &strike=ghview::strikes[side];
            if(strike.age){
                float kick=(strike.heavy?.065f:.038f)*strike.age/10.f;
                target[1]+=kick*((strike.age/2)%2?1.f:-1.f);
            }
            // Sample the boom in one pass over the live room collision. Pull in
            // immediately, then ease back out after a corner has cleared.
            float pivot[]={loadFloat(ram,word(actors[side]+0xf0)),e.y+1.35f,loadFloat(ram,word(actors[side]+0xf0)+8)};
            if(captive){
                std::memcpy(pivot,target,sizeof pivot);
                Segment options[2]{};bool blocked[2]{};
                for(int i=0;i<2;i++)for(int n=0;n<3;n++){
                    options[i].a[n]=target[n];
                    options[i].d[n]=(origin[n]-target[n])*(i && n!=1?-1.f:1.f);
                }
                if(sightBlocked(ram,options,2,blocked)&&blocked[0]&&!blocked[1])
                    for(int n=0;n<3;n++)origin[n]=target[n]+options[1].d[n];
            }
            constexpr int steps=24;
            Segment rays[steps]{};
            bool hit[steps]{};
            for(int j=0;j<steps;j++)
                for(int k=0;k<3;k++){
                    rays[j].a[k]=pivot[k];
                    rays[j].d[k]=(origin[k]-pivot[k])*float(j+1)/steps;
                }
            float limit=1.f;
            if(sightBlocked(ram,rays,steps,hit)){
                for(int j=0;j<steps;j++)if(hit[j]){
                    limit=std::max(.025f,float(j)/steps-.055f);
                    break;
                }
            }
            e.reach=std::min(limit,e.reach+.055f);
            for(int k=0;k<3;k++)origin[k]=pivot[k]+(origin[k]-pivot[k])*e.reach;
            if(e.reach<.55f){
                float close=1.f-e.reach/.55f;
                // Look down from above the shoulder rather than into the head.
                origin[1]+=1.35f*close;
                target[1]-=.28f*close;
                target[0]+=sx*.55f*close;target[2]+=sz*.55f*close;
            }
            float fov=59.f-2.f*f+6.f*e.back;
            if(large)fov+=10.f*f;
            if(!captive)fov+=8.f*e.demonMix;
            fov+=(1.f-e.reach)*14.f;
            if(std::getenv("GHR_DUO_TEST") && (finishing(ram,actors[0])||finishing(ram,actors[1])) && splitSerial%30<2)
                KM_INFO(Game,"SHOT side="<<side<<" finish="<<finish<<" blend="<<f<<" fov="<<fov<<" reach="<<e.reach<<" xz="<<target[0]<<","<<target[2]<<" actor="<<e.x<<","<<e.z);

            bool shared=valid(ghview::jointTarget) && !ghview::paused[0] && !ghview::paused[1];
            if(ghview::paused[0]||ghview::paused[1])shot={};
            if(shared){
                auto a=word(actors[0]+0xf0),b=word(actors[1]+0xf0);
                float dx=ghview::formationX,dz=ghview::formationZ,travel=ghview::flight;
                for(int k=0;k<3;k++)shot.aim[k]=(loadFloat(ram,a+4*k)+loadFloat(ram,b+4*k))*.5f;
                float center=.53f+.40f*travel;
                shot.aim[0]-=dx*center;shot.aim[2]-=dz*center;
                shot.aim[1]+=1.05f;
                Segment view[2]{};bool wall[2]{};
                for(int i=0;i<2;i++){
                    std::memcpy(view[i].a,shot.aim,12);
                    float scale=(i?1.f:-1.f)*(2.5f+.36f*travel),back=2.f+.48f*travel;
                    view[i].d[0]=dz*scale+dx*back;view[i].d[1]=1.f+.12f*travel;view[i].d[2]=-dx*scale+dz*back;
                }
                sightBlocked(ram,view,2,wall);
                if(!shot.sign)shot.sign=wall[0]?1.f:-1.f;
                int pick=shot.sign>0;
                if(wall[pick]&&!wall[!pick]){pick=!pick;shot.sign=-shot.sign;}
                for(int k=0;k<3;k++){
                    float goal=shot.aim[k]+view[pick].d[k];
                    shot.eye[k]=shot.mix?shot.eye[k]+.22f*(goal-shot.eye[k]):goal;
                }
                shot.mix=1;
            }else shot.mix=std::max(0.f,shot.mix-.06f);
            if(shot.mix>0){
                for(int k=0;k<3;k++){
                    origin[k]+=(shot.eye[k]-origin[k])*shot.mix;
                    target[k]+=(shot.aim[k]-target[k])*shot.mix;
                }
                fov+=(53.f-fov)*shot.mix;
            }else shot.sign=0;
            const auto &menu=ghview::techniques[side];
            if(menu.on){
                // cSubScr Techniques +0x16c598 hides the stage, enemies, effects and HUD.
                const auto flags=word(0x747a80);
                ghview::hiddenLayers=0x7e000000u&~flags;
                auto masked=flags|ghview::hiddenLayers;
                std::memcpy(ram+0x747a80,&masked,4);
                if(std::isfinite(menu.eye[2]) && std::abs(menu.eye[2])>0.1f){
                    for(int k=0;k<3;k++){
                        target[k]=pivot[k]+menu.target[k];
                        origin[k]=pivot[k]+menu.eye[k];
                    }
                    target[1]-=1.35f;origin[1]-=1.35f;
                    if(menu.fov>5.f && menu.fov<130.f)fov=menu.fov;
                }
            }
            std::memcpy(ram+cam+0x200,target,12);
            std::memcpy(ram+cam+0x210,origin,12);
            std::memcpy(ram+cam+0x250,&fov,4);
            for(auto &s:ghview::strikes)if(s.age)--s.age;
            ++splitSerial;
            const unsigned layers=(unsigned(ghview::paused[0])|(unsigned(ghview::paused[1])<<1))<<29;
            if(shared)notifyView(0,0,0);
            else notifyView((splitSerial&0x1fffffffu)|layers|(ghview::paused[side]?0x80000000u:0u),word(actors[0]+0x548),word(actors[1]+0x548));
            if(splitSerial<=6 || splitSerial%300==0) KM_INFO(Game,"SPLIT camera "<<splitSerial<<" side "<<side<<" at "<<e.x<<" "<<e.z<<" yaw "<<e.yaw);
            return true;
        }
