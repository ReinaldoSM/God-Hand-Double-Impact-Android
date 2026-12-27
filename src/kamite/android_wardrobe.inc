// God Hand: Double Impact | Morebs | 2026-12-17 | Added in this modified distribution | GPL-3.0
#include <map>
#include <array>
#include "imgui_internal.h"
#include "kamite/skins.h"
#include "kamite/coop_preview.h"
namespace wardrobe {
static ImTextureData* images[2]{};
static ImFont* fontUI=nullptr;
struct Vertex { float x,y,z; };
struct Mesh {
    std::vector<Vertex> pose,projected;
    std::vector<ImVec2> uv;
    std::vector<unsigned short> indices;
    std::vector<unsigned> atlas;
    std::vector<unsigned char> paired;
    // Gene has coplanar front/back triangles with different UVs. Mark only
    // reversed pairs, so genuinely single-sided geometry keeps both views.
    void findPairs(){
        paired.assign(indices.size()/3,0);
        using Point=std::array<float,9>;
        std::vector<Point> keys(uv.size());
        for(size_t i=0;i<keys.size();++i){
            unsigned j=0;
            for(auto frame:{0u,frames/2,frames-1}){
                const auto &v=pose[frame*keys.size()+i];
                keys[i][j++]=v.x;keys[i][j++]=v.y;keys[i][j++]=v.z;
            }
        }
        std::map<std::array<Point,3>,size_t> seen;
        for(size_t k=0;k<indices.size();k+=3){
            std::array<Point,3> face{keys[indices[k]],keys[indices[k+1]],keys[indices[k+2]]};
            std::rotate(face.begin(),std::min_element(face.begin(),face.end()),face.end());
            if(face[0]==face[1] || face[0]==face[2] || face[1]==face[2])continue;
            seen.emplace(face,k/3);
            std::swap(face[1],face[2]);
            auto rev=seen.find(face);
            if(rev!=seen.end())paired[k/3]=paired[rev->second]=1;
        }
    }
    unsigned frames{}, singleSidedFrom{};
    float duration{};
    int current=-1;
    bool load(int id){
        if(current==id)return !atlas.empty();
        *this=Mesh{};
        current=id;
        density=id>=5?230.f:288.f;
        std::stringstream in(std::ios::binary|std::ios::in|std::ios::out);
        try {
            kamite::coop_preview::Mesh baked{};
            baked.id=id;
            baked.bake(in,id==11?duoskin::azelBody:id>=5?duoskin::extra[id-5]:duoskin::packs[id][0],id==11?duoskin::azelCoat:duoskin::packs[id>=5?4:id][1]);
            in.seekg(0);
        } catch(const std::exception &e){
            std::fprintf(stderr,"Skin Select %d: %s\n",id,e.what());
            return false;
        }
        unsigned n=0,count=0;
        in.read((char*)&n,4).read((char*)&count,4).read((char*)&frames,4).read((char*)&duration,4);
        if(!in||!n||n>10000||!count||count>18000||count%3||!frames||frames>240||!(duration>.01f && duration<60))return false;
        std::vector<unsigned> pixels(1024*1024);
        uv.resize(n);indices.resize(count);pose.resize(n*frames);projected.resize(n);
        in.read((char*)pixels.data(),pixels.size()*sizeof(unsigned)).read((char*)uv.data(),8*n).read((char*)indices.data(),2*count).read((char*)pose.data(),12*n*frames);
        if(!in||*std::max_element(indices.begin(),indices.end())>=n)return false;
        for(const auto &pt:uv)if(!std::isfinite(pt.x)||!std::isfinite(pt.y))return false;
        for(const auto &pt:pose)if(!(fabsf(pt.x)<8 && fabsf(pt.y)<8 && fabsf(pt.z)<8))return false;
        singleSidedFrom=count;
        char tag[4];
        unsigned start=0;
        if((id==0 || id==3 || id==11) && in.read(tag,4) && !memcmp(tag,"FACE",4) &&
           in.read((char*)&start,4) && start<count && start%3==0)
            singleSidedFrom=start;
        if(id==0)findPairs();
        atlas.swap(pixels);
        if(std::getenv("GHR_TEST_WARDROBE"))fprintf(stderr,"Wardrobe mesh %d loaded %u vertices\n",id,n);
        return true;
    }
    // Each player needs an independent surface even when both select the same skin.
    static constexpr int W=384, H=576, unit=288;
    static unsigned blend(unsigned a,unsigned b,unsigned t){
        constexpr unsigned mask=0x00ff00ff;
        const unsigned lo=(((a&mask)*(256-t)+(b&mask)*t)>>8)&mask;
        const unsigned hi=((((a>>8)&mask)*(256-t)+((b>>8)&mask)*t)>>8)&mask;
        return lo|(hi<<8);
    }
    unsigned sample(float u,float v) const {
        const float tx=std::clamp(u*1024.f-.5f,0.f,1022.99f);
        const float ty=std::clamp(v*1024.f-.5f,0.f,1022.99f);
        const int x=int(tx), y=int(ty);
        const unsigned a=unsigned((tx-x)*256),b=unsigned((ty-y)*256);
        auto p=atlas.data()+y*1024+x;
        return blend(blend(p[0],p[1],a),blend(p[1024],p[1025],a),b);
    }
    void raster(unsigned *pixels,float *depth){
        std::fill_n(pixels,W*H,0u);
        std::fill_n(depth,W*H,-FLT_MAX);
        for(size_t k=0;k<indices.size();k+=3){
            const int ia=indices[k],ib=indices[k+1],ic=indices[k+2];
            const auto a=projected[ia],b=projected[ib],c=projected[ic];
            const float bx=b.x-a.x,by=b.y-a.y,cx=c.x-a.x,cy=c.y-a.y;
            const float det=bx*cy-by*cx;
            // Projection flips Y. Only draw the facing side of Devilhand's
            // coat, otherwise its red lining covers the outside at equal depth.
            if(fabsf(det)<.0001f || ((k>=singleSidedFrom || (!paired.empty() && paired[k/3])) && det>0))continue;
            const int left=std::max(0,int(std::min({a.x,b.x,c.x})));
            const int right=std::min(W-1,int(std::max({a.x,b.x,c.x})));
            const int top=std::max(0,int(std::min({a.y,b.y,c.y})));
            const int bottom=std::min(H-1,int(std::max({a.y,b.y,c.y})));
            const float inv=1.f/det;
            for(int y=top;y<=bottom;y++){
                const float dy=y+.5f-a.y;
                for(int x=left;x<=right;x++){
                    const float dx=x+.5f-a.x;
                    const float v=(dx*cy-dy*cx)*inv,w=(dy*bx-dx*by)*inv,u=1.f-v-w;
                    if(std::min({u,v,w})<-.00001f)continue;
                    const float z=u*a.z+v*b.z+w*c.z;
                    const int off=y*W+x;
                    if(z<=depth[off])continue;
                    const unsigned color=sample(u*uv[ia].x+v*uv[ib].x+w*uv[ic].x,
                                                u*uv[ia].y+v*uv[ib].y+w*uv[ic].y);
                    if((color&IM_COL32_A_MASK)<(96u<<IM_COL32_A_SHIFT))continue;
                    depth[off]=z;
                    pixels[off]=color|IM_COL32_A_MASK;
                }
            }
        }
    }
    float density=384.f;
    void draw(ImDrawList *d,int side,float x,float y,float scale,float yaw){
        auto &tex=images[side];
        if(!tex){
            tex=IM_NEW(ImTextureData)();
            tex->Create(ImTextureFormat_RGBA32,W,H);
            ImGui::RegisterUserTexture(tex);

        }

        float time=float(fmod(ImGui::GetTime(),duration)/duration*frames);
        unsigned frame=unsigned(time)%frames,n=unsigned(uv.size());
        float f=time-floorf(time),c=cosf(yaw),s=sinf(yaw);
        for(unsigned i=0;i<n;i++){
            auto a=pose[frame*n+i],b=pose[((frame+1)%frames)*n+i];
            float u=a.x+(b.x-a.x)*f,v=a.y+(b.y-a.y)*f,w=a.z+(b.z-a.z)*f;
            projected[i]={W*.5f+density*(u*c+w*s),H-4-density*v,w*c-u*s};
        }
        static std::vector<float> depth(W*H);
        raster(static_cast<unsigned*>(tex->GetPixels()),depth.data());
        if(tex->Status==ImTextureStatus_OK){
            tex->UpdateRect={0,0,W,H};
            tex->Updates.resize(0);tex->Updates.push_back(tex->UpdateRect);
            tex->Status=ImTextureStatus_WantUpdates;
        }
        const float r=scale/density;
        d->AddImage(tex->GetTexRef(),{x-W*.5f*r,y-(H-4)*r},{x+W*.5f*r,y+4*r});
    }
};
static void render(){
    static Mesh models[2];
    bool show=false,done[2]{};
    int sel[2]{};
    duoskin::overlayReady=true;
    for(int side=0;side<2;++side){
        unsigned hint=duoskin::pauseHint[side].load();
        if(!hint)continue;
        auto size=ImGui::GetIO().DisplaySize;
        float f=size.y*.024f;
        auto dl=ImGui::GetForegroundDrawList();
        auto text=[&](float y,const char* str){
            auto font=fontUI?fontUI:ImGui::GetFont();
            float width=font->CalcTextSizeA(f,1e5f,0,str).x;
            float x=(size.x-width)*.5f;
            y=(side+y)*size.y*.5f;
            dl->AddRectFilled({x-10,y-3},{x+width+10,y+f+3},IM_COL32(15,9,4,232),4);
            dl->AddText(font,f,{x,y},IM_COL32(255,211,117,255),str);
        };
        if(hint==2){
            text(.69f,"VOLTAR AO MENU PRINCIPAL?");
            text(.76f,"O progresso sem salvar sera perdido.");
            text(.83f,"A  CONFIRMAR     B  CANCELAR");
        }else text(.90f,"Y   /   MENU PRINCIPAL");
    }
    if(!duoskin::available()){
        if(models[0].current!=-1)for(auto &m:models)m=Mesh{};
        return;
    }
    {
        std::lock_guard guard(duoskin::lock);
        show=duoskin::open;
        for(int i=0;i<2;i++){done[i]=duoskin::ready[i];sel[i]=duoskin::choice[i];}
    }
    auto *d=ImGui::GetForegroundDrawList();
    auto sz=ImGui::GetIO().DisplaySize;
    float z=std::min(sz.x/1280,sz.y/720);
    if(z<=0)return;
    auto pt=[&](float x,float y){return ImVec2(sz.x*.5f+(x-640)*z,sz.y*.5f+(y-360)*z);};
    constexpr ImU32 gold=IM_COL32(86,241,212,255),bronze=IM_COL32(49,134,140,255),pale=IM_COL32(230,241,248,255),black=IM_COL32(9,7,6,255);
    auto label=[&](float x,float y,float h,ImU32 color,std::string str){
        auto font=fontUI?fontUI:ImGui::GetFont();
        auto a=font->CalcTextSizeA(h*z,FLT_MAX,0,str.c_str());
        x-=a.x/(2*z);
        d->AddText(font,h*z,pt(x+1.5f,y+2),black,str.c_str());
        d->AddText(font,h*z,pt(x,y),color,str.c_str());
    };
    auto panel=[&](float x,float y,float w,float h,bool hot=false){
        d->AddRectFilled(pt(x,y),pt(x+w,y+h),hot?IM_COL32(86,46,11,247):IM_COL32(17,14,12,228),5*z);
        d->AddRect(pt(x,y),pt(x+w,y+h),hot?gold:bronze,5*z,2*z);
        d->AddRect(pt(x+4,y+4),pt(x+w-4,y+h-4),IM_COL32(229,179,102,85),3*z);
    };
    if(!show){
        if(models[0].current!=-1)for(auto &m:models)m=Mesh{};
        panel(464,652,352,48);
        label(640,662,25,gold,"[ Y / TRIANGULO ]  SKINS");
        return;
    }
    d->AddRectFilled({0,0},sz,black);
    d->PushClipRect({0,0},sz,true);
    for(int row=0;row<24;row++)for(int col=-18;col<34;col++){
        float x=col*84.f+(row%2)*42.f,y=row*30.f;
        float light=std::max(0.f,1.f-fabsf(fmodf(x+680,640)-320)/390-fabsf(y-304)/480);
        int v=16+int(70*light)+(row*237+col*73+90)%13;
        d->AddRectFilledMultiColor(pt(x,y),pt(x+82,y+28),IM_COL32(v,v*2/3,v/2,255),IM_COL32(v,v*2/3,v/2,255),IM_COL32(v/2,v/3,v/4,255),IM_COL32(v*3/4,v/2,v/3,255));
    }
    panel(630,18,20,659);
    for(int i=0;i<2;i++){
        float l=i*640.f,x=l+320;
        for(int j=0;j<18;j++){
            auto a=pt(i?1280-j*16.f:j*16.f,143-j*9.f);
            d->AddEllipse(a,{16*z,(j%2?4:9)*z},bronze,i?.52f:-.52f,12,3*z);
        }
        panel(l+(i?404:12),44,224,66);
        label(l+(i?516:124),56,40,gold,i?"PLAYER 2":"PLAYER 1");

        int id=unsigned(sel[i])<12?sel[i]:0;
        auto feet=pt(x,645);
        d->AddEllipseFilled(feet,{143*z,20*z},IM_COL32(0,0,0,170));
        if(models[i].load(id))models[i].draw(d,i,feet.x,feet.y,z*(id==5?264:id==4?312:301),(i?-.34f:.34f)+.14f*sinf(float(ImGui::GetTime())*.72f));
        else label(x,245,25,pale,"Prévia indisponível");
        panel(l+42,430,556,215);
        label(l+181,448,23,gold,"PERSONAGEM");
        label(l+450,446,27,pale,id==11?"<   AZEL   >":id>=8?"<   CAPANGA   >":id==7?"<   BELZE   >":id==6?"<   SHANNON   >":id==5?"<   ELVIS   >":id==4?"<   OLIVIA   >":"<   GENE   >");
        d->AddLine(pt(l+55,482),pt(l+585,482),bronze,2*z);
        label(l+139,494,23,gold,"TRAJE");
        const char* names[]={"DEFAULT (GENE)","KARATE","CARNIVAL","DEVILHAND","DEFAULT (OLIVIA)","ELVIS (HUMANO)","SHANNON","BELZE (HUMANO)","PADRÃO","VARIAÇÃO 2","VARIAÇÃO 3","DEVIL HAND"};
        for(int k=0;k<(id==11?1:id>=8?3:id>=4?1:4);k++){
            int skin=id==11?11:id>=8?8+k:id>=4?id:k;
            if(skin==id)panel(l+320,489+37.f*k,258,36,true);
            label(l+449,494+37.f*k,23,skin==id?gold:pale,names[skin]);
        }
        panel(l+86,559,176,53,done[i]);
        label(l+174,572,25,done[i]?gold:pale,done[i]?(i?"P2 PRONTO!":"P1 PRONTO!"):"[ A ]  SALVAR");
    }
    panel(419,18,442,92,true);label(640,29,65,gold,"SKIN SELECT");
    panel(506,108,268,39);label(640,114,24,pale,"DOUBLE IMPACT");
    panel(0,667,1280,53);
    label(183,683,21,pale,"[ A ]  SALVAR     [ B ]  VOLTAR");
    label(640,683,18,pale,"[ LB / RB ]  PERSONAGEM     [ CIMA / BAIXO ]  TRAJE");
    label(1105,683,17,gold,"[ START ]  SALVAR AMBOS E SAIR");
    d->PopClipRect();
}
}
