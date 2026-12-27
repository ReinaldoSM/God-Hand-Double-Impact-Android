// Morebs | 26/12/2026 | Double Hell | GPL-3.0
// Double Impact | Four difficulties using the native three visible plates.
struct DifficultyWheel {
    struct Art {float uv[6];uint8_t page;};
    Art art[3][3]{};
    uint32_t owner=0;
    int logical=-1,physical=-1;
    uint32_t slots[3][3]{};
    void set(uint32_t entry,const Art &a){
        memcpy(at(entry+104),a.uv,24);*at(entry+139)=a.page;
    }
    void reset(){
        if(owner && valid(owner,0xd4) && rd32(owner+0x68)==38){
            for(int i=0;i<3;i++)for(int j=0;j<3;j++){
                auto ent=slots[i][j];
                if(valid(ent,172)&&*at(ent+42)==32+i*3+j)set(ent,art[i][j]);
            }
        }
        owner=0;logical=physical=-1;
    }
    void confirm(uint32_t self){
        if(owner!=self || logical<0 || rd32(self+28)!=unsigned(physical))return;
        auto save=rd32(0x569b70);
        if(!save||!valid(save,0xbbc))return;
        // cCoreSave state bits: bit 0 stays owned by the native health gauge.
        // Only mark newly selected Hard; older difficulty 2 slots stay Double Hell.
        auto &bits=*at(save+0xbbb);
        bits=uint8_t((bits&0x7f)|(logical==2?0x80:0));
        if(std::getenv("GHR_DUO_TEST") && rd32(self+8)==0)KM_INFO(Game,"Level confirmed "<<logical);
    }
    void init(uint32_t self,uint32_t e[][3]){
    auto pack=rd32(self+0xd0);
    if(!valid(pack,16)||rd32(pack)!=2||rd32(pack+8)!=0x6d80)return;
    auto table=pack+0x6d80;
    if(!valid(table,32)||rd32(table)!=11||rd32(table+24)!=0x91dc0)return;
    auto sheet=table+rd32(table+24);
    if(!valid(sheet,0x85e0)||rd32(sheet+32)!=0xe1310000)return;

        auto tex=at(sheet+224);
    std::array<unsigned,8192> inv{};
    for(unsigned i=0;i<8192;++i)inv[GSPSMCT32::addrPSMCT32(0,1,i%64,i/64)>>2]=4*i;
    auto pixel=[&](int x,int y)->uint8_t&{
        unsigned a=GSPSMT8::addrPSMT8(0,4,x,y);
        return tex[inv[a>>2]+(a&3)];
    };

    constexpr uint8_t letters[][7]={
        {30,27,27,27,27,27,30},{14,27,27,27,27,27,14},{27,27,27,27,27,27,14},
        {30,27,27,30,27,27,30},{24,24,24,24,24,24,31},{31,24,24,30,24,24,31},
        {27,27,27,31,27,27,27},{31,24,24,30,24,24,31},{24,24,24,24,24,24,31},
        {24,24,24,24,24,24,31},{24,24,24,24,24,0,24}};

        // The right side of the Hard page is outside all three retail UVs.
        for(int y=0;y<76;y++)for(int x=172;x<256;x++)pixel(x,y)=0;
        for(int n=0;n<11;++n)for(int y=0;y<28;y++)for(int x=0;x<5;x++){
            if(!(letters[n][y/4]&(16>>x)))continue;
            int u=176+n*6+(n>=6?4:0)+x+(27-y)/11;
            pixel(u,y+1)=1;
            for(int dy=-6;dy<=6;++dy)for(int dx=-3;dx<=3;dx++){
                int v=255-5*(4*dx*dx+dy*dy);
                if(v>75){auto &p=pixel(u+dx,y+39+dy);if(p<v)p=uint8_t(v);}
            }
        }
        for(int i=0;i<3;i++)for(int j=0;j<3;j++){
            slots[i][j]=e[i][j];
            memcpy(art[i][j].uv,at(e[i][j]+104),24);art[i][j].page=*at(e[i][j]+139);
        }
        owner=self;
        KM_INFO(Game,"Double Hell title ready");
    }
    void update(uint32_t self,int step,int &cursor,uint32_t e[][3]){
        if(!std::getenv("GHR_LOCAL_COOP")||step!=1||cursor<0||cursor>2||rd32(self+0x68)!=38)return;
        for(int i=0;i<3;i++)for(int j=0;j<3;j++)if(!e[i][j]||!valid(e[i][j],172))return;
        if(owner!=self){reset();init(self,e);}
        if(!owner)return;
        if(cursor==physical)return;
        logical=physical<0?cursor:(logical+((cursor+3-physical)%3==1?1:3))%4;
        int target=logical==3?2:logical;
        if(target!=cursor){
            uint32_t xy[3][3][2],phase[3];
            for(int i=0;i<3;i++){
                phase[i]=rd32(self+48+4*i);
                for(int j=0;j<3;j++)for(int a=0;a<2;a++)xy[i][j][a]=rd32(e[i][j]+56+8*a);
            }
            for(int i=0;i<3;i++){
                int src=(i+cursor-target+3)%3;
                memcpy(at(self+48+4*i),&phase[src],4);
                for(int j=0;j<3;j++)for(int a=0;a<2;a++)memcpy(at(e[i][j]+56+8*a),&xy[src][j][a],4);
            }
            cursor=target;
            memcpy(at(self+28),&target,4);memcpy(at(self+32),&target,4);
        }
        physical=cursor;
        for(int dir=-1;dir<=1;dir++){
            int id=(logical+dir+4)%4,slot=(cursor+dir+3)%3;
            for(int j=0;j<3;j++){
                Art a=art[id==3?2:id][j];
                if(id==3){
                    if(j==2)a.uv[0]=207;
                    else{a.uv[0]=j?166.f:150.f;a.uv[2]=(j?172.25f:173.5f)/256;a.uv[4]=(j?254.75f:250.5f)/256;}
                }
                set(e[slot][j],a);
            }
        }
        if(std::getenv("GHR_DUO_TEST"))KM_INFO(Game,"Level focus "<<logical<<" native="<<cursor);
    }
} levelWheel;
