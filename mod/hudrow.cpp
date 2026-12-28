#include "codepins.h"
#include "image.h"
#include "hudrow.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::hudrow {
namespace {
constexpr uint32_t MaxLabel=0xe8,SkipLabel=0xbc;
constexpr uint64_t PadTable=0x173f4;constexpr size_t PadTableLen=235;
constexpr double Pi=3.14159265358979323846;
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
std::string num(double v){char b[40];std::snprintf(b,sizeof b,"%.3f",v);return b;}
bool pointerLike(uint64_t v){return v>=0x10000&&v<0x800000000000ULL;}
template<class T> std::optional<T> rd(const discovery::Sampler& s,uint64_t a){T v{};if(!a||!s.read(a,&v,sizeof v))return std::nullopt;return v;}
std::optional<uint64_t> ptrAt(const discovery::Sampler& s,uint64_t a){const auto v=rd<uint64_t>(s,a);if(!v||!pointerLike(*v))return std::nullopt;return v;}
std::string un(const std::optional<uint32_t>& v){return v?std::to_string(*v):"unknown";}
std::string hx(const std::optional<uint32_t>& v){return v?hex(*v):"unknown";}
float selectorAngle(double ex,double ey,float fx,float fy,double rx,double ry){
    float a=std::atan2(-float(rx-ex),float(ry-ey))-std::atan2(-fx,fy);
    a=std::fmod(a,float(2*Pi));if(a>float(Pi))a-=float(2*Pi);else if(a<-float(Pi))a+=float(2*Pi);return std::fabs(a);}
}
uint8_t inputSource(const discovery::Sampler& s,mod::ImageBase base,uint64_t porter){
    const auto controller=porter?ptrAt(s,porter+game::DSPlayerEntity::Controller):std::nullopt;
    if(!controller||rd<uint64_t>(s,*controller)!=base+game::DSPlayerController::Vtable)return SourceNone;
    const auto state=ptrAt(s,*controller+game::DSPlayerController::State);
#ifndef MUTANT_HANDPROMPT_INPUT_TYPE
    if(!state||rd<uint64_t>(s,*state)!=base+game::DSPlayerState::Vtable)return SourceNone;
#else
    if(!state)return SourceNone;
#endif
    const auto action=ptrAt(s,*state+0x828);
    if(!action||rd<uint64_t>(s,*action)!=actionVtable(base))return SourceNone;
    const auto pad=ptrAt(s,*action+0x60);
    const auto input=pad?ptrAt(s,*pad+PadInput):std::nullopt;
    const auto device=input?ptrAt(s,*input+InputDevice):std::nullopt;
    return device?rd<uint8_t>(s,*device+InputSourceAt).value_or(SourceNone):SourceNone;
}
std::string validateRow(uint32_t label,uint32_t function){
#ifndef MUTANT_PROMPTLAB_ROW_LABEL
    if(label>MaxLabel||label==SkipLabel)return "label "+hex(label)+" is not in the game's label table (0..0xe8 except 0xbc)";
#endif
#ifndef MUTANT_PROMPTLAB_ROW_FUNCTION
    if(function>MaxFunction)return "function "+hex(function)+" is not an EDSFunction (0..0x14a)";
#endif
    return {};}
std::optional<RowText> rowText(const std::string& h){
    RowText t{};
    if(h.size()%4||h.size()>4*MaxRowText||h.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return std::nullopt;
    for(size_t i=0;i<h.size()/4;++i)t[i]=uint16_t(std::stoul(h.substr(4*i,4),nullptr,16));
#ifndef MUTANT_PROMPTLAB_TEXT_UTF16
    for(size_t i=0;i<h.size()/4;++i){
        const uint16_t u=t[i];
        if(!u||(u<0x20&&u!=0xa)||u==0x7f)return std::nullopt;
        if(u>=0xd800&&u<=0xdbff){if(++i>=h.size()/4||t[i]<0xdc00||t[i]>0xdfff)return std::nullopt;}
        else if(u>=0xdc00&&u<=0xdfff)return std::nullopt;
    }
#endif
    return t;}
std::optional<uint32_t> rowKey(uint32_t vk){
    // The game's own list of names for EKeyCode (at 0x3b9e6b0): the letters, the digits and F1..F12 stand in order, 0 before 1.
#ifndef MUTANT_PROMPTLAB_KEY_DOMAIN
    if(vk>='A'&&vk<='Z')return 0x64+(vk-'A');
#else
    if(vk>='A'&&vk<='Z')return vk;
#endif
    if(vk>='0'&&vk<='9')return 0x5a+(vk-'0');
    constexpr uint32_t F1=0x70,F12=0x7b,GameF1=0x4e;
    if(vk>=F1&&vk<=F12)return vk-F1+GameF1;
    switch(vk){case 0x24:return 0x18;case 0x23:return 0x19;case 0x2d:return 0x1c;case 0x2e:return 0x1d;}   // Home, End, Insert, Delete
    return std::nullopt;}
// ---- the direct HUD row ----
Header makeHeader(uint32_t token,uint32_t action,uint32_t label,uint8_t source,uint32_t function){
    Header h{};
    // 0x302b940: token and action zero, label zero, both descriptors {source 7, function -1, style 0}.
    for(size_t d:{size_t(RowDesc1),size_t(RowDesc2)}){h[d]=SourceNone;const uint32_t none=FunctionNone;std::memcpy(h.data()+d+4,&none,4);}
    std::memcpy(h.data()+RowToken,&token,4);std::memcpy(h.data()+RowAction,&action,4);std::memcpy(h.data()+RowLabelAt,&label,4);
    h[RowDesc1]=source;std::memcpy(h.data()+RowDesc1+4,&function,4);
    return h;}
int pickRow(const uint8_t active[RowCount],const uint32_t token[RowCount]){
#ifndef MUTANT_PROMPTLAB_ROW_OWN
    for(int i=0;i<RowCount;++i)if(active[i]&&token[i]==ModToken)return i;
#endif
    for(int i=0;i<RowCount;++i)if(!active[i])return i;
#ifndef MUTANT_PROMPTLAB_ROW_FULL
    return -1;
#else
    return RowCount;
#endif
}
RowSelection rowSelect(const RowRequest& rq,const RowPicture& pic){
    RowSelection r;
    if(!rq.gated){r.ok=true;return r;}
    if(!pic.porterOk){r.why="the porter's place is not readable";return r;}
    if(rq.body>=pic.bodies||rq.body>=MaxRowBodies){r.why="the chosen body is not drawn";return r;}
    const Vec3& b=pic.at[rq.body];
    const double dx=b[0]-pic.pos[0],dy=b[1]-pic.pos[1];
#ifndef MUTANT_PROMPTLAB_ROW_PLANAR
    r.dist=std::sqrt(dx*dx+dy*dy);
#else
    const double dz=b[2]-pic.pos[2];r.dist=std::sqrt(dx*dx+dy*dy+dz*dz);
#endif
#ifndef MUTANT_PROMPTLAB_ROW_RANGE_TEST
    if(r.dist>rq.range){r.why="the porter is outside the range of the body";return r;}
#endif
    const float ang=r.dist<1e-6?0.0f:selectorAngle(pic.pos[0],pic.pos[1],pic.fwd[0],pic.fwd[1],b[0],b[1]);
    r.angleDeg=double(ang)*180.0/Pi;
#ifndef MUTANT_PROMPTLAB_ROW_FACING
    if(ang>float(RowConeDeg*Pi/180.0)){r.why="the porter is not facing the body";return r;}
#endif
    r.ok=true;return r;}

void RowShow::step(const discovery::Sampler& s,mod::ImageBase base,uint64_t P,const RowRequest& rq,const RowPicture& pic,const RowNative& n,RowBoard& out){
    uint64_t A=0;
    {const auto U=ptrAt(s,base+HudGlobal);const auto a=U?ptrAt(s,*U+HudActionSource):std::nullopt;if(a)A=*a;}
    auto emit=[&](RowEvent::Kind k,const char* why,int row){RowEvent e;e.kind=k;e.why=why;e.row=row;e.label=rq.label;e.function=rq.function;out.push(e);};
    auto removeOwned=[&](int keep0=-1,int keep1=-1){
        if(!A)return;
        for(int i=0;i<RowCount;++i){if(i==keep0||i==keep1)continue;
            const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
            const auto tok=rd<uint32_t>(s,r+RowToken);const auto act=rd<uint8_t>(s,r+RowActive);
            if(tok&&act&&*act&&(*tok==ModToken||*tok==DetailsToken)){
#ifndef MUTANT_PROMPTLAB_ROWS_OFF
                n.remove(A,i);
#else
                if(*tok==ModToken)n.remove(A,i);
#endif
            }
        }
    };
    // Hides the row (removing it only while its token is still in it) and says why, once per change.
    auto hide=[&](const char* why){
        if(rq.strict)out.appearance({rq.gen,false,why});
        if(showing_){
            removeOwned();
#ifdef MUTANT_PROMPTLAB_ROW_TOKEN
            if(A&&index_>=0&&index_<RowCount)n.remove(A,index_);
#endif
            emit(RowEvent::Stopped,why,index_);showing_=false;index_=-1;refused_=why;return;}
        if(rq.on&&(!refused_||std::strcmp(refused_,why)))emit(RowEvent::Refused,why,-1);
        refused_=why;};
    if(!rq.on){if(showing_)hide("asked off");refused_=nullptr;return;}
    if(!pic.play||!pic.world)return hide("the game is not in play");
    if(!P)return hide("no pad operator");
    const auto D=ptrAt(s,P+PadInput);if(!D)return hide("the pad operator's input block is not readable");
    const auto played=rd<uint8_t>(s,*D+PlayByte);
    if(!played||!*played)return hide("the producer is not drawing rows (not in play)");
    if(!A)return hide("the HUD action source is not reachable");
    const auto special=rd<int32_t>(s,A+ActSpecialMode);
    if(!special)return hide("the HUD source mode is not readable");
#ifndef MUTANT_PROMPTLAB_ROW_SPECIAL
    if(*special!=0)return hide("the HUD is in special mode (A+0x220 is not 0)");
#endif
    // The input source as the producer reads it: *(*(P+0x1158)+0x3d10)+5, a null device meaning "none" (7).
    const auto dev=rd<uint64_t>(s,*D+InputDevice);
#ifndef MUTANT_PROMPTLAB_ROW_DEVICE
    if(!dev||!*dev)return hide("the input device is null");
#endif
    const auto src=dev&&*dev?rd<uint8_t>(s,*dev+InputSourceAt):std::optional<uint8_t>(SourceNone);
    if(!src)return hide("the input device is not readable");
#ifndef MUTANT_PROMPTLAB_ROW_SOURCE
    if(*src==SourceNone)return hide("the input source is 7 (none)");
#endif
#ifndef MUTANT_HANDPROMPT_SOURCE
    if(rq.keyboardOnly&&!keyboardSource(*src)){
        // Literals only: refused_ keeps the pointer to tell a new reason from the same one.
        static const char* const Not[]={"input source is 0 (no device), not a keyboard (1 or 2)","","",
            "input source is 3 (a controller), not a keyboard (1 or 2)","input source is 4 (a controller), not a keyboard (1 or 2)",
            "input source is 5 (a controller), not a keyboard (1 or 2)","input source is 6 (a controller), not a keyboard (1 or 2)"};
        return hide(*src<7?Not[*src]:"input source is above 7, not a keyboard (1 or 2)");}
#endif
    // The internal action of the label: the first index of the label in the pad operator's table (0x27a2030's own scan).
    if(!actionOk_||actionP_!=P||actionGen_!=rq.gen||actionFor_!=rq.label){
        actionOk_=false;actionP_=P;actionGen_=rq.gen;actionFor_=rq.label;
        for(size_t k=0;k<PadTableLen;++k){const auto v=rd<uint32_t>(s,P+PadTable+4*k);if(!v)break;if(*v==rq.label){action_=uint32_t(k);actionOk_=true;break;}}}
    if(!actionOk_)return hide("the label is not in the game's label table");
    uint32_t detailAction=0;bool detailOk=!rq.details;
    if(rq.details)for(size_t k=0;k<PadTableLen;++k){const auto v=rd<uint32_t>(s,P+PadTable+4*k);if(!v)break;if(*v==rq.detail.label){detailAction=uint32_t(k);detailOk=true;break;}}
    if(!detailOk)return hide("the details label is not in the game's label table");
    if(rq.gated){const RowSelection sel=rowSelect(rq,pic);if(!sel.ok)return hide(sel.why);}
    uint8_t active[RowCount]{};uint32_t token[RowCount]{};
    for(int i=0;i<RowCount;++i){
        const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
        const auto a=rd<uint8_t>(s,r+RowActive);const auto t=rd<uint32_t>(s,r+RowToken);
        if(!a||!t)return hide("a HUD row is not readable");
        active[i]=*a;token[i]=*t;}
    int i=pickRow(active,token),j=-1;
    if(rq.details){
        i=-1;
        for(int k=0;k<RowCount;++k)if(!active[k]||token[k]==ModToken||token[k]==DetailsToken){
            if(i<0)i=k;else{j=k;break;}}
#ifndef MUTANT_PROMPTLAB_ROWS_CAPACITY
        if(j<0)return hide("two free HUD rows are needed");
#else
        if(j<0)j=i;
#endif
#ifdef MUTANT_PROMPTLAB_ROWS_ORDER
        std::swap(i,j);
#endif
    }
    if(i<0||i>=RowCount)return hide("all eight HUD rows are in use");
    removeOwned(i,j);
    const Header h=makeHeader(ModToken,action_,rq.label,*src,rq.function);
    n.add(A,i,h);n.available(A,i,0);n.executed(A,i,0);n.feedback(A,i,0);n.progress(A,i,0.0f);
    const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
    const auto a=rd<uint8_t>(s,r+RowActive);const auto t=rd<uint32_t>(s,r+RowToken);
    if(!a||!t||!*a||*t!=ModToken)return hide("the game's adder did not take the row");
    if(rq.details){
#ifndef MUTANT_PROMPTLAB_ROWS_DISTINCT
        const uint32_t detailToken=DetailsToken;
#else
        const uint32_t detailToken=ModToken;
#endif
        const Header dh=makeHeader(detailToken,detailAction,rq.detail.label,*src,rq.detail.function);
        n.add(A,j,dh);n.available(A,j,0);n.executed(A,j,0);n.feedback(A,j,0);n.progress(A,j,0.0f);
        const auto da=rd<uint8_t>(s,A+RowsAt+RowStride*uint64_t(j)+RowActive);
        const auto dt=rd<uint32_t>(s,A+RowsAt+RowStride*uint64_t(j)+RowToken);
        if(!da||!dt||!*da||*dt!=DetailsToken){removeOwned();return hide("the game's adder did not take the details row");}
    }
    if(!showing_)emit(RowEvent::Showing,"",i);
    showing_=true;index_=i;refused_=nullptr;}

const codepins::Table& rowCode(){
    // The producer's head differs between the builds. The row helpers exist in the Steam build only: the Xbox build inlines
    // their work into the producer (xboxRowPins checks that code), so each is absent there by design.
    static const codepins::Table t{
        {"row producer",0x27d1460,{0x40,0x55,0x53,0x56,0x48,0x8d,0xac,0x24},
            {{"xbox",{0x40,0x55,0x53,0x48,0x8d,0xac,0x24,0x38,0xe4,0xff,0xff,0xb8,0xc8,0x1c,0x00,0x00}}}},
        {"row adder",0x30495b0,{0x40,0x57,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x02,0x00,0x00,0x00,0x49,0x8b,0xf8},{{"xbox",{}}}},
        {"row availability setter",0x3046810,{0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x49,0xc3},{{"xbox",{}}}},
        {"row executed setter",0x3046830,{0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4a,0xc3},{{"xbox",{}}}},
        {"row feedback setter",0x3046850,{0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4b,0xc3},{{"xbox",{}}}},
        {"row progress setter",0x3046870,{0x83,0xfa,0x08,0x7d,0x23,0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2f,0xc2,0x77,0x0c},{{"xbox",{}}}},
        {"row remover",0x302fe70,{0x83,0xfa,0x08,0x7d,0x57,0x45,0x33,0xc9,0x48,0x63,0xd2,0x48,0xc1,0xe2,0x06,0x48},{{"xbox",{}}}},
    };
    return t;}
namespace {
bool pinIs(const discovery::Sampler& s,const char* name){
    for(const auto& p:rowCode())if(p.name==name){
#ifndef MUTANT_PROMPTLAB_PRODUCER_STEAM_BYTES
        return codepins::differs(s,p).empty();
#else
        auto q=p;q.builds.clear();return codepins::differs(s,q).empty();
#endif
    }
    return false;}
bool xboxRows(const discovery::Sampler& s){
#ifndef MUTANT_HANDPROMPT_XBOX_ROWS_STEAM
    return codepins::buildName(s)=="xbox";
#else
    (void)s;return false;
#endif
}
}
const std::vector<codepins::OnlyPin>& xboxRowPins(){
    // Inside the Xbox producer (0x28551a0), where the Steam build calls its row helpers: the pointers to a row's
    // state bytes (+0x4b, +0x49, +0x4a, +0x44, +0x48), the add (the source mode at +0x220, the row compare, the header
    // copy, +0x48 set and +0x4d cleared), and the clearing of the rows after the last (descriptors {7,-1,0}).
    static const std::vector<codepins::OnlyPin> pins={
        {"HUD row state pointers",image::BuildOnly{"xbox",0x28558c1},
         {0x4d,0x8d,0x78,0x4b,0x49,0x8d,0x48,0x49,0x4c,0x89,0x7c,0x24,0x38,0x49,0x8d,0x50,0x4a,0x48,0x89,0x4c,0x24,0x50,0x4d,0x8d,0x70,0x44}},
        {"HUD row add",image::BuildOnly{"xbox",0x2855b44},
         {0x41,0x83,0xb8,0x20,0x02,0x00,0x00,0x00,0x45,0x8b,0xb4,0xb6,0xf4,0x73,0x01,0x00,0x44,0x89,0x75,0x90,0x75,0x61,0x83,0xff,0x08,0x7d,0x5c,0x44,0x39,0x3b,0x75,0x20,0x39,0x73,0x04,0x75,0x1b,0x44,0x39,0x73,0x08,0x75,0x15,0x48,0x8d,0x55,0x94,0x49,0x8b,0xcd,0xe8,-1,-1,-1,-1,0x4c,0x8b,0x44,0x24,0x58,0x84,0xc0,0x75,0x37,0xc5,0xfb,0x10,0x45,0x94,0x8b,0x45,0x9c,0x44,0x89,0x3b,0x89,0x73,0x04,0x44,0x89,0x73,0x08,0xc4,0xc1,0x7b,0x11,0x45,0x00,0xc5,0xfb,0x10,0x45,0xa0,0x41,0x89,0x45,0x08,0x8b,0x45,0xa8,0xc4,0xc1,0x7b,0x11,0x04,0x24,0x41,0x89,0x44,0x24,0x08,0xc6,0x43,0x28,0x01,0xc6,0x43,0x2d,0x00}},
        {"HUD row clear",image::BuildOnly{"xbox",0x2855d41},
         {0x48,0x63,0xd7,0x48,0x8b,0xbc,0x24,0xf0,0x1c,0x00,0x00,0x48,0x83,0xfa,0x08,0x7d,0x63,0x49,0x83,0xc0,0x44,0x48,0x8b,0xca,0x48,0xc1,0xe1,0x06,0x49,0x03,0xc8,0x45,0x33,0xc0,0x0f,0x1f,0x40,0x00,0x66,0x0f,0x1f,0x84,0x00,0x00,0x00,0x00,0x00,0x48,0x8d,0x41,0xe8,0x4c,0x89,0x41,0xdc,0x44,0x89,0x41,0xe4,0x48,0x3b,0xc1,0x74,0x17,0xc6,0x00,0x07,0xc7,0x40,0x04,0xff,0xff,0xff,0xff,0x44,0x89,0x40,0x08,0x48,0x83,0xc0,0x0c,0x48,0x3b,0xc1,0x75,0xe9,0x4c,0x89,0x01,0x48,0xff,0xc2,0x66,0x44,0x89,0x41,0x08,0x4c,0x89,0x41,0x0c,0x4c,0x89,0x41,0x14,0x48,0x83,0xc1,0x40,0x48,0x83,0xfa,0x08}}};
    return pins;
}
namespace xboxrows {
namespace {
uint8_t* row(void* A,int i){return static_cast<uint8_t*>(A)+RowsAt+RowStride*uint64_t(i);}
}
void add(void* A,int i,const void* header){
    int32_t mode;std::memcpy(&mode,static_cast<uint8_t*>(A)+ActSpecialMode,4);
    if(mode!=0||i<0||i>=RowCount)return;
    uint8_t* r=row(A,i);const auto* h=static_cast<const uint8_t*>(header);
    // The game's own test: the three ints and both descriptors (a byte, two ints each) are the same: nothing changed.
    bool same=std::memcmp(r,h,12)==0;
    for(unsigned d=0;same&&d<2;++d){const unsigned at=RowDesc1+12*d;same=r[at]==h[at]&&std::memcmp(r+at+4,h+at+4,8)==0;}
    if(same)return;
    std::memcpy(r,h,0x24);   // token, action, label, both descriptors, as the game's add copies them
    r[RowActive]=1;r[0x2d]=0;
}
void available(void* A,int i,uint8_t v){if(i>=0&&i<RowCount)row(A,i)[RowAvailable]=v;}
void executed(void* A,int i,uint8_t v){if(i>=0&&i<RowCount)row(A,i)[RowExecuted]=v;}
void feedback(void* A,int i,uint8_t v){if(i>=0&&i<RowCount)row(A,i)[RowFeedbackAt]=v;}
void progress(void* A,int i,float v){
    if(i<0||i>=RowCount)return;
    float out=0.0f;if(0.0f<=v)out=v<1.0f?v:1.0f;   // the game's: negative (and not-a-number) is 0, above 1 is 1
    std::memcpy(row(A,i)+RowProgressAt,&out,4);}
void remove(void* A,int i){
    if(i<0||i>=RowCount)return;
    uint8_t* r=row(A,i);
    std::memset(r,0,8);std::memset(r+8,0,4);
    for(unsigned d=0;d<2;++d){uint8_t* e=r+RowDesc1+12*d;e[0]=7;const int32_t none=-1,zero=0;std::memcpy(e+4,&none,4);std::memcpy(e+8,&zero,4);}
    std::memset(r+RowProgressAt,0,8);std::memset(r+RowShownAt,0,2);std::memset(r+RowTextsAt,0,16);   // +0x24 progress..+0x2b, +0x2c, +0x30, +0x38
}
}
std::string checkRowSite(const discovery::Sampler& s,mod::ImageBase base){
    (void)base;
    const bool xbox=xboxRows(s);
    uint8_t got[12]{};
    if(!codepins::read(s,s.base+RowSite-7,got,12))return "the producer's call site is not readable";
#ifndef MUTANT_PROMPTLAB_ROW_SITE
    // The game's own bytes (codepins.h: the mod's own call is read as the original; the padding below tells a second install).
    static const codepins::Pin sitePin{"producer call site",RowSite-7,std::vector<int16_t>(RowSiteBytes,RowSiteBytes+12),
        {{"xbox",{0x48,0x8b,0x8e,0x20,0x04,0x00,0x00,0xe8,-1,-1,-1,-1}}}};
    if(!codepins::differs(s,sitePin).empty())
        return "the producer's call site differs from build 13300582 (not the original call)";
    if(!codepins::reaches(s,"producer call",RowSite,1,5,RowProducer).empty())return "the producer's call does not target 0x27d1460";
#endif
    uint8_t pad[12]{};
    if(!s.read(xbox?s.base.only(XboxRowStub):s.base+RowStub,pad,12))return "the stub padding is not readable";
    for(uint8_t b:pad)if(b!=0xcc)return "the stub padding is in use";
    if(!pinIs(s,"row producer"))return "the producer's first bytes differ from build 13300582";
    if(xbox){
        // No row helper functions there: their work is inlined into the producer, where the layout is checked (xboxrows).
        for(const auto& p:xboxRowPins())if(!codepins::compare(s,p).empty())return "the producer's row code differs: "+codepins::compare(s,p);
        return {};}
    if(!pinIs(s,"row adder"))return "the row adder's bytes differ from build 13300582";
    if(!pinIs(s,"row availability setter")||!pinIs(s,"row executed setter")||!pinIs(s,"row feedback setter"))
        return "a row state setter's bytes differ from build 13300582";
    if(!pinIs(s,"row progress setter"))return "the row progress setter's bytes differ from build 13300582";
    if(!pinIs(s,"row remover"))return "the row remover's bytes differ from build 13300582";
    return {};}

const std::array<RowPin,10> RenderPins={{
    {RowUpdate,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0xc5},{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}},
    {StringCtor,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66},{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}},
    {StringRelease,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f}},
    {TextSet,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
    {KeyLookup,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
    {ImageSet,{0x48,0x85,0xd2,0x75,0x0b,0x48,0x8b,0x41,0x28,0x48,0x8b,0x90,0xb8,0x00,0x00,0x00},{},true},
    {KeyEntryCtor,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41},{0x48,0x89,0x5c,0x24,0x10,0x56,0x48,0x83,0xec,0x20,0xc5,0xf8,0x10,0x02,0x33,0xf6}},
    {KeyEntryUpdate,{0x48,0x85,0xd2,0x0f,0x84,0x7c,0x00,0x00,0x00,0x55,0x48,0x83,0xec,0x20,0x48,0x89},{},true},
    {KeyPairRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x41,0x08,0x00,0x00,0x00},{},true},
    {FadeSet,{0xc5,0xe0,0x57,0xdb,0xc5,0xf8,0x2f,0xd3,0x76,0x3a,0xc5,0xfa,0x10,0x89,0xa8,0x00}}
}};
namespace {
bool onXbox(const discovery::Sampler& s){return codepins::buildName(s)=="xbox";}
codepins::Pin renderPin(const RowPin& p){
    codepins::Pin pin{"renderer target",p.rva,std::vector<int16_t>(p.bytes.begin(),p.bytes.end())};
    if(!p.xbox.empty()||p.noXbox)pin.builds.push_back({"xbox",p.xbox});
    return pin;}
}
const codepins::Table& xboxKeyPins(){
    static const codepins::Table t={
        {"image texture set",ImageTexture,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20}}}},
        // The whole head up to the UUID compare: the handle's layout the mod relies on (+0x18, +0x20).
        {"keycap handle set",KeyHandleSet,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x41,0x0f,0xb6,0xf0},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x02,0x48,0x8b,0xd9,0x48,0x8b,0x08,0x48,0x85,0xc9,0x74,-1,0x48,0x83,0x79,0x10,0x00,0x75,-1,0x48,0x83,0x79,0x18,0x00,0x74,-1,0x48,0x8b,0x41,0x10,0x48,0x39,0x43,0x18}}}},
        {"keycap handle stop",KeyHandleStop,{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x83,0xec,0x20,0x48,0x83,0x79,0x38,0x00,0x0f,0xb6,0xf2},{{"xbox",{0x40,0x53,0x57,0x41,0x57,0x48,0x83,0xec,0x30,0x45,0x33,0xff,0x48,0x89,0x74,0x24,0x60,0x44,0x89,0x7c,0x24,0x20,0x48,0x8b,0xf9}}}}};
    return t;}
const std::vector<codepins::OnlyPin>& xboxKeyPlaces(){
    static const std::vector<codepins::OnlyPin> pins={
        {"keycap handle destructor",{"xbox",0x38611c0},{0x40,0x53,0x48,0x83,0xec,0x20,0x33,0xd2,0x48,0x8b,0xd9,0xe8,0x20,0x01,0x00,0x00}},
        {"sized delete",{"xbox",0x3decab0},{0xe9,0xab,0x62,0xbb,0xfd,0xcc,0xcc,0xcc}},
        // The entry's inlined release in its constructor: stop(handle,0), the slot cleared, the destructor, delete(handle,0x48).
        {"keycap pair release",{"xbox",0x3858495},{0x33,0xd2,0xe8,0x54,0x8e,0x00,0x00,0x48,0x8b,0x7b,0x10,0x48,0x85,0xff,0x74,0x17,0x48,0x8b,0xcf,0x48,0x89,0x73,0x10,0xe8,0x0f,0x8d,0x00,0x00,0x8d,0x56,0x48,0x48,0x8b,0xcf,0xe8}},
        // The key-help resource's place in the collection, read by the entry update (mov r11,[rax+0x338]).
        {"key help resource",{"xbox",0x385a0b7},{0x4c,0x8b,0x98,0x38,0x03,0x00,0x00}}};
    return pins;}
namespace xboxkeys {
void update(const Calls& c,KeyEntry& entry,uint64_t icon){
    if(!icon)return;
    for(size_t i=0;i<2;++i){
        const uint64_t reference=icon+IconReferences+8*i,object=**reinterpret_cast<const uint64_t* const*>(reference);
#ifndef MUTANT_XBOXKEYS_EMPTY_REFERENCE
        if(!object||(!*reinterpret_cast<const uint64_t*>(object+TextureUuid)&&!*reinterpret_cast<const uint64_t*>(object+TextureUuid+8)))continue;
#else
        (void)object;
#endif
        if(entry[2+2*i])entry[3+2*i]=c.set(entry[2+2*i],reference);
    }
}
void release(const Calls& c,uint64_t* pair){
    pair[1]=0;const uint64_t handle=pair[0];if(!handle)return;
#ifndef MUTANT_XBOXKEYS_NO_STOP
    c.stop(handle);
#endif
#ifndef MUTANT_XBOXKEYS_KEPT
    pair[0]=0;
#endif
    c.destroy(handle);
#ifndef MUTANT_XBOXKEYS_LEAK
    c.free(handle);
#endif
}
}
std::string checkRowRenderer(const discovery::Sampler& s,mod::ImageBase base){
#ifndef MUTANT_PROMPTLAB_RENDER_PIN
    for(const auto& p:RenderPins){
        const auto pin=renderPin(p);
        if(p.noXbox&&onXbox(s))continue;   // inlined there: what the mod calls instead is checked below
        if(!codepins::differs(s,pin).empty())return "renderer target "+hex(p.rva)+" differs from build 13300582";}
    if(onXbox(s)){
        for(const auto& p:xboxKeyPins())if(const auto why=codepins::compare(s,p);!why.empty())return "the keycap code differs: "+why;
        for(const auto& p:xboxKeyPlaces())if(const auto why=codepins::compare(s,p);!why.empty())return "the keycap code differs: "+why;}
    const auto slot=rd<uint64_t>(s,base+RowUpdateSlot);
    if(!slot||*slot!=base+RowUpdate)return "the action renderer update slot differs from build 13300582";
#else
    (void)s;(void)base;
#endif
    return {};}
namespace {
bool elementType(const discovery::Sampler& s,uint64_t e,mod::ImageBase base,uint64_t vt){
    const auto v=rd<uint64_t>(s,e);
#ifndef MUTANT_PROMPTLAB_RENDER_TYPE
    return pointerLike(e)&&v&&*v==base+vt;
#else
    (void)base;(void)vt;return pointerLike(e)&&v;
#endif
}
bool uiString(const discovery::Sampler& s,uint64_t at){
    const auto h=ptrAt(s,at);const auto n=h?rd<int32_t>(s,*h+8):std::nullopt;
#ifndef MUTANT_PROMPTLAB_RENDER_STRING
    return n&&*n>=0&&*n<=4096;
#else
    return n.has_value();
#endif
}
std::string textHex(const discovery::Sampler& s,uint64_t e){
    const auto h=ptrAt(s,e+TextString);const auto n=h?rd<int32_t>(s,*h+8):std::nullopt;
    if(!n||*n<0||*n>4096)return "unknown";
    std::string out;
    for(int i=0;i<std::min(*n,int(MaxRowText));++i){const auto u=rd<uint16_t>(s,*h+0x10+2*uint64_t(i));if(!u)return "unknown";
        char b[5];std::snprintf(b,sizeof b,"%04x",*u);out+=b;}
    return out+(*n>int(MaxRowText)?" (truncated)":"");}
bool renderSource(const discovery::Sampler& s,mod::ImageBase base,uint64_t logic,uint64_t& A){
    if(!elementType(s,logic,base,RowLogicVtable))return false;
    const auto U=ptrAt(s,base+HudGlobal);const auto current=U?ptrAt(s,*U+HudActionSource):std::nullopt;
    const auto source=ptrAt(s,logic+RenderSource);
    if(!current||!source)return false;
#ifndef MUTANT_PROMPTLAB_RENDER_SOURCE
    if(*current!=*source)return false;
#endif
    const auto special=rd<int32_t>(s,*source+ActSpecialMode);const auto mode=rd<int32_t>(s,logic+0xc0);
    if(!special||!mode)return false;
#ifndef MUTANT_PROMPTLAB_RENDER_MODE
    if(*special||*mode)return false;
#endif
    A=*source;return true;}
bool keyboardTable(const discovery::Sampler& s,uint64_t manager,uint64_t& table,uint32_t& cap){
    const auto t=ptrAt(s,manager+0x20);const auto c=rd<uint32_t>(s,manager+0x2c);
#ifndef MUTANT_PROMPTLAB_RENDER_TABLE
    if(!t||!c||!*c||*c>4096||(*c&(*c-1)))return false;
#endif
    table=t.value_or(0);cap=c.value_or(0);return true;
}
}
std::array<uint32_t,4> keyboardBinding(uint32_t key){
#ifndef MUTANT_PROMPTLAB_KEY_TAG
    return {2,0,0,key}; // EKeyCode: tag 1 is EMouseButton, despite both using integer constants.
#else
    return {1,0,0,key};
#endif
}
void ExtraKeycap::report(const std::string& status){
    if(status==last_)return;
    last_=status;lines_.push_back("PROMPT row keycap "+status);
}
void ExtraKeycap::reset(const KeycapNative& n){
    if(constructed_){
        const auto normal=entry_[2],hold=entry_[4];
#ifndef MUTANT_PROMPTLAB_KEY_RELEASE
        n.release(entry_.data()+4);n.release(entry_.data()+2);
#endif
        report("released: normal-handle="+hex(normal)+" hold-handle="+hex(hold));
    }
    entry_={};constructed_=attempted_=loaded_=applied_=false;epoch_={};last_.clear();
}
void ExtraKeycap::sync(const discovery::Sampler& s,mod::ImageBase base,uint64_t world,const KeycapNative& n){
    const auto U=ptrAt(s,base+HudGlobal);
    const auto service=U?ptrAt(s,*U+0x3c0):std::nullopt;
    const auto collection=U?ptrAt(s,*U+0x388):std::nullopt;
    const auto help=collection?ptrAt(s,*collection+keyHelpAt(s.base)):std::nullopt;
    const std::array<uint64_t,4> epoch={world,U.value_or(0),service.value_or(0),help.value_or(0)};
#ifndef MUTANT_PROMPTLAB_KEY_EPOCH
    if(epoch!=epoch_)reset(n);
#endif
    epoch_=epoch;
}
uint64_t ExtraKeycap::step(const discovery::Sampler& s,mod::ImageBase base,uint64_t world,const KeycapNative& n,uint32_t wanted){
#ifndef MUTANT_PROMPTLAB_KEY_CHANGED
    if(wanted!=key_)reset(n);
#endif
    key_=wanted;
    sync(s,base,world,n);
    const uint64_t help=epoch_[3];
    auto refuse=[&](const char* why){report(std::string("refused: ")+why);return uint64_t(0);};
    if(!world||!epoch_[1]||!epoch_[2]||!help)return refuse("HUD streaming/resource not ready");
    if(!n.construct||!n.update||!n.release)return refuse("native streaming helpers unavailable");
    if(!elementType(s,help,base,KeyHelpVtable))return refuse("key-help resource type differs");
    const auto count=rd<uint32_t>(s,help+0x30);const auto array=ptrAt(s,help+0x38);
#ifndef MUTANT_PROMPTLAB_KEY_RESOURCE_BOUND
    if(!count||!*count||*count>512||!array)return refuse("keyboard resource list not ready or out of bounds");
#endif
    uint64_t icon=0;
    for(uint32_t i=0;i<count.value_or(0);++i){
        const auto resource=ptrAt(s,array.value_or(0)+8*uint64_t(i));
        if(!resource||!elementType(s,*resource,base,KeyCodeVtable))return refuse("keyboard resource entry type differs");
        const auto key=rd<uint32_t>(s,*resource+0x20);
        if(!key)return refuse("keyboard resource key unreadable");
#ifndef MUTANT_PROMPTLAB_KEY_MATCH
        if(*key!=wanted)continue;
#endif
#ifndef MUTANT_PROMPTLAB_KEY_DUPLICATE
        if(icon)return refuse("duplicate key resource");
#endif
        const auto input=ptrAt(s,*resource+0x28);
        if(!input||!elementType(s,*input,base,InputIconVtable))return refuse("the key's input-icon resource type differs");
        icon=*input;
    }
    if(!icon)return refuse("key absent from keyboard resource list");
    // 0x1de1350 dereferences the cptr's indirection, then tests its object's UUID at +0x10/+0x18.
    // Validate both references before the updater can call it; a missing hold UUID is allowed.
#ifndef MUTANT_PROMPTLAB_KEY_REFERENCE
    for(uint64_t offset:{uint64_t(0x20),uint64_t(0x28)}){
        const auto ref=ptrAt(s,icon+offset);const auto object=ref?rd<uint64_t>(s,*ref):std::nullopt;
        if(!object)return refuse("key texture reference unreadable");
        if(!*object){if(offset==0x20)return refuse("key normal texture reference empty");continue;}
        if(!pointerLike(*object))return refuse("key texture reference invalid");
        const auto lo=rd<uint64_t>(s,*object+0x10),hi=rd<uint64_t>(s,*object+0x18);
        if(!lo||!hi)return refuse("key texture UUID unreadable");
        if(offset==0x20&&!*lo&&!*hi)return refuse("key normal texture UUID empty");
    }
#endif
#ifndef MUTANT_PROMPTLAB_KEY_ONCE
    if(!attempted_){
#else
    {
#endif
        attempted_=true;constructed_=true; // partial construction is still destructible (null pairs are accepted)
        n.construct(entry_,keyboardBinding(wanted));
        report("requested: EKeyCode "+hex(wanted)+" resource="+hex(icon)+" normal-handle="+hex(entry_[2])+" hold-handle="+hex(entry_[4]));
    }
#ifndef MUTANT_PROMPTLAB_KEY_ALLOC
    if(!pointerLike(entry_[2])||!pointerLike(entry_[4]))return refuse("stream handle allocation failed");
#endif
    n.update(entry_,icon); // same object refs each frame: polls, does not allocate a new entry
    const auto flags=rd<uint8_t>(s,entry_[2]+0x40);
#ifndef MUTANT_PROMPTLAB_KEY_PENDING
    if(!flags||(*flags&6))return 0; // dirty/loading; the updater can return the game's placeholder texture
#endif
    if(!pointerLike(entry_[3]))return 0;
    if(!loaded_){report("loaded: normal texture="+hex(entry_[3]));loaded_=true;}
    return entry_[3];
}
std::vector<std::string> KeycapReport::step(const discovery::Sampler& s,mod::ImageBase base){
    if(logged_)return {};
    const auto U=ptrAt(s,base+HudGlobal);const auto manager=U?ptrAt(s,*U+0x3c8):std::nullopt;
    uint64_t table=0;uint32_t cap=0;if(!manager||!keyboardTable(s,*manager,table,cap))return {};
    std::vector<uint32_t> keys;
    for(uint32_t i=0;i<cap;++i){
        const uint64_t slot=table+0x18*uint64_t(i);const auto hash=rd<uint32_t>(s,slot);
        if(!hash)return {};
        if(!*hash)continue;
        const auto key=rd<uint32_t>(s,slot+8);const auto entry=ptrAt(s,slot+0x10);
        if(!key||!entry)return {};
        const auto texture=rd<uint64_t>(s,*entry+0x18);if(!texture)return {};
#ifndef MUTANT_PROMPTLAB_KEY_REPORT_READY
        const auto handle=ptrAt(s,*entry+0x10);const auto flags=handle?rd<uint8_t>(s,*handle+0x40):std::nullopt;
        if(!flags||(*flags&6))continue;
#endif
        if(pointerLike(*texture))keys.push_back(*key);
    }
    std::sort(keys.begin(),keys.end());keys.erase(std::unique(keys.begin(),keys.end()),keys.end());
    std::string line="PROMPT row keyboard keycaps loaded (EKeyCode):";
    for(uint32_t key:keys){line+=" "+hex(key);if(key>=0x64&&key<=0x7d)line+="("+std::string(1,char('A'+key-0x64))+")";}
    if(keys.empty())line+=" none";
#ifndef MUTANT_PROMPTLAB_KEY_REPORT_ONCE
    logged_=true;
#endif
    return {line};
}
std::string renderRow(const discovery::Sampler& s,mod::ImageBase base,uint64_t logic,const RowRequest& rq,const RowPicture& pic,const RowRenderNative& n){
    uint64_t A=0;
    std::string refusal;unsigned matched=0;
    if(!pic.play||!pic.world||!renderSource(s,base,logic,A))return "renderer/source not ready";
    for(int i=0;i<RowCount;++i){
        const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
        const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
        const auto active=rd<uint8_t>(s,item+RenderActive);
#ifndef MUTANT_PROMPTLAB_RENDER_OWN
        if(!token||!cached||(*token!=ModToken&&*token!=DetailsToken)||*cached!=*token||!active||!*active)continue;
#else
        if(!token||!cached||!active||!*active)continue;
#endif
        if(rq.strict&&rd<uint8_t>(s,r+RowActive)!=1)continue;
        ++matched;
        const bool details=*token==DetailsToken;
#ifdef MUTANT_PROMPTLAB_ROWS_TEXT
        const RowContent& appearance=static_cast<const RowContent&>(rq);
#else
        const RowContent& appearance=details?rq.detail:static_cast<const RowContent&>(rq);
#endif
        const bool on=rq.on&&(!details||rq.details);
        // The source and the renderer must both still identify this row as ours. No retained element pointers.
        const auto text=ptrAt(s,item+RenderText),caution=ptrAt(s,item+RenderCaution);
        if(!text||!caution||!elementType(s,*text,base,TextVtable)||!elementType(s,*caution,base,TextVtable)||
           !uiString(s,*text+TextString)||!uiString(s,*caution+TextString)||!uiString(s,item+RenderString))return "text elements not ready";
        for(uint64_t e:{*text,*caution}){
            if(on&&appearance.text[0]){
#ifndef MUTANT_PROMPTLAB_RENDER_TEXT
                n.text(e,appearance.text);
#endif
            }else{
#ifndef MUTANT_PROMPTLAB_RENDER_RESTORE
                n.nativeText(e,item+RenderString); // label's string, including after `text` with no payload / off
#endif
            }
        }
        if(on&&!appearance.glyphOff&&appearance.vk){
            const auto applyKey=[&]()->std::string{
            const auto key=rowKey(appearance.vk);if(!key)return "unknown Windows VK";
            const auto U=ptrAt(s,base+HudGlobal);const auto manager=U?ptrAt(s,*U+0x3c8):std::nullopt;
            uint64_t table=0;uint32_t cap=0;
            if(!manager||!keyboardTable(s,*manager,table,cap))return "keyboard icon table not ready";
            const auto glyph=ptrAt(s,item+RenderGlyph);
            if(!glyph||!elementType(s,*glyph,base,ImageVtable))return "glyph element not ready";
            if(!n.key||!n.image)return "the keyboard glyph lookup is not available on this build";
            uint64_t texture=n.key(*manager,keyboardBinding(*key));
#ifndef MUTANT_PROMPTLAB_KEY_EXTRA
            if(!pointerLike(texture)&&n.extraKey)texture=n.extraKey();
#endif
#ifndef MUTANT_PROMPTLAB_RENDER_LOADED
            if(!pointerLike(texture))return "the normal keycap is not loaded";
#endif
            n.image(*glyph,texture);
            return {};};
            const std::string why=applyKey();if(!why.empty())refusal=why;
        }
    }
#ifndef MUTANT_HANDPROMPT_PAIR
    if(rq.strict&&rq.on&&matched!=(rq.details?2u:1u))return "matching active source/cached mod rows not ready";
#endif
    return refusal;}
void RowGlyphs::report(unsigned row,const std::string& status){
    if(last_[row]==status)return;
    last_[row]=status;lines_.push_back("PROMPT row glyph "+std::to_string(row)+" "+status);
}
void RowGlyphs::restore(const discovery::Sampler& s,mod::ImageBase base,const RowRenderNative& n){
    // The item may now be native, inactive or in another source/mode. Undo our opacity before native setup/animation.
    // A destroyed/replaced image must never be dereferenced for a write, even during unload.
    std::vector<Saved> pending;
    for(const auto& old:saved_){
        const auto image=ptrAt(s,old.logic+old.offset);
        std::array<uint8_t,16> uuid{};
#ifndef MUTANT_PROMPTLAB_GLYPH_IDENTITY
        if(!elementType(s,old.logic,base,RowLogicVtable)||!image||*image!=old.image||
           !elementType(s,*image,base,ImageVtable)||rd<uint64_t>(s,*image+0x28)!=old.resource||
           !s.read(*image+8,uuid.data(),uuid.size())||uuid!=old.uuid)continue;
#else
        (void)image;(void)uuid;(void)base;
#endif
        Fade current{};
        if(!s.read(old.image+FadeAt,current.data(),sizeof current))continue;
#ifndef MUTANT_PROMPTLAB_GLYPH_CHANGED
        if(current!=Fade{})continue; // a native writer already replaced our zero opacity/rate
#endif
#ifndef MUTANT_PROMPTLAB_GLYPH_RESTORE
        if(!n.restoreFade||!n.restoreFade(old.image,old.fade))pending.push_back(old);
#else
        (void)n;
#endif
    }
    saved_=std::move(pending);
}
std::string RowGlyphs::step(const discovery::Sampler& s,mod::ImageBase base,uint64_t logic,const RowRequest& rq,const RowPicture& pic,const RowRenderNative& n){
    uint64_t A=0;
    const bool pending=!saved_.empty();std::string failure;
    for(unsigned row=0;row<2;++row){
        const bool requested=rq.on&&(row==0||rq.details);
        const bool off=requested&&(row==0?rq.glyphOff:rq.detail.glyphOff);
        if(!off){if(requested||!last_[row].empty())report(row,pending?"on refused: previous opacity restore is pending":"on applied: native opacity restored");if(pending)failure="previous opacity restore is pending";continue;}
        auto refuse=[&](const char* why){failure=why;report(row,std::string("off refused: ")+why);};
        if(pending){refuse("previous opacity restore is pending");continue;}
        if(!pic.play||!pic.world||!renderSource(s,base,logic,A)){refuse("renderer/source not ready");continue;}
        bool found=false;
        for(int i=0;i<RowCount;++i){
            const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
            const uint32_t want=row?DetailsToken:ModToken;
            const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
            const auto active=rd<uint8_t>(s,item+RenderActive),sourceActive=rd<uint8_t>(s,r+RowActive);
#ifndef MUTANT_PROMPTLAB_GLYPH_OWN
            if(!token||*token!=want||!cached||*cached!=want||!active||!*active||!sourceActive||!*sourceActive)continue;
#else
            (void)token;(void)cached;(void)active;(void)sourceActive;(void)want;
#endif
            found=true;
            std::vector<Saved> pair;
            for(uint64_t off:{RenderGlyph,RenderGlyph+0x90}){
                Saved old;old.logic=logic;old.offset=RenderStride*uint64_t(i)+off;
                const auto image=ptrAt(s,item+off);
                if(!image||!elementType(s,*image,base,ImageVtable))break;
                old.image=*image;
                const auto resource=ptrAt(s,*image+0x28);
                if(!resource||!s.read(*image+8,old.uuid.data(),old.uuid.size())||!s.read(*image+FadeAt,old.fade.data(),sizeof old.fade))break;
                old.resource=*resource;
#ifndef MUTANT_PROMPTLAB_GLYPH_FINITE
                if(!std::isfinite(old.fade[0])||old.fade[0]<0||old.fade[0]>1||!std::isfinite(old.fade[1]))break;
#endif
                // Image elements must belong exclusively to this row; do not hide a shared template/native image.
                bool shared=false;
                for(int j=0;j<RowCount;++j)for(uint64_t d:{RenderGlyph,RenderGlyph+0x90}){
                    if(j==i&&d==off)continue;
                    const auto other=rd<uint64_t>(s,logic+RenderStride*uint64_t(j)+d);
                    if(!other||*other==*image)shared=true;
                }
#ifndef MUTANT_PROMPTLAB_GLYPH_SHARED
                if(shared)break;
#else
                (void)shared;
#endif
                pair.push_back(old);
            }
            if(pair.size()!=2||!n.hideGlyph||!n.restoreFade){refuse("two exclusive HUDImage elements with readable opacity are required");break;}
            bool applied=true;
            for(const auto& old:pair){
                // Save before the call, so a partial failure is still reversible.
                saved_.push_back(old);
#ifndef MUTANT_PROMPTLAB_GLYPH_HIDE
                if(!n.hideGlyph(old.image)){applied=false;break;}
#endif
#ifdef MUTANT_PROMPTLAB_GLYPH_SECOND
                break;
#endif
            }
            if(!applied){restore(s,base,n);refuse("opacity setter refused writable memory");}
            else report(row,"off applied: both HUDImage glyphs have zero opacity");
            break;
        }
        if(!found)refuse("matching active source/cached mod row not ready");
    }
    return failure;
}
std::string renderPair(const discovery::Sampler& s,mod::ImageBase base,uint64_t logic,const RowRequest& rq,const RowPicture& pic,
                       const RowRenderNative& n,RowGlyphs& glyphs,const RowNative& rows,const std::function<void()>& refresh){
    auto why=renderRow(s,base,logic,rq,pic,n);
    const auto glyphWhy=glyphs.step(s,base,logic,rq,pic,n);
    if(rq.strict&&why.empty())why=glyphWhy;
#ifndef MUTANT_HANDPROMPT_ATOMIC
    if(rq.strict&&!why.empty()){
        glyphs.restore(s,base,n);
        const auto U=ptrAt(s,base+HudGlobal);const auto A=U?ptrAt(s,*U+HudActionSource):std::nullopt;
        if(A)for(int i=0;i<RowCount;++i){const auto token=rd<uint32_t>(s,*A+RowsAt+RowStride*uint64_t(i));
            if(token&&(*token==ModToken||*token==DetailsToken))rows.remove(*A,i);}
        refresh();
    }
#else
    (void)rows;(void)refresh;
#endif
    return why;
}

std::vector<std::string> rowElements(const discovery::Sampler& s,mod::ImageBase base,uint64_t logic){
    uint64_t A=0;if(!renderSource(s,base,logic,A))return {"PROMPT row elements refused: renderer/source not ready"};
    std::vector<std::string> out={"PROMPT row elements logic="+hex(logic)+" A="+hex(A)+" (after native update)"};
    for(int i=0;i<RowCount;++i){
        const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
        const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
        std::string line="PROMPT row elements row "+std::to_string(i)+" token="+hx(token)+" cached="+hx(cached);
        for(const auto off:{RenderText,RenderCaution,RenderGlyph,RenderGlyph+0x90}){
            const auto e=ptrAt(s,item+off);line+=" +"+hex(off)+"="+(e?hex(*e):"unknown");
            if(off==RenderText||off==RenderCaution)line+=" text="+(e&&elementType(s,*e,base,TextVtable)?textHex(s,*e):"unknown");
            else {const auto fade=e&&elementType(s,*e,base,ImageVtable)?rd<float>(s,*e+FadeAt):std::nullopt;line+=" opacity="+(fade?num(*fade):"unknown");}}
        out.push_back(line);
    }
    return out;}

std::vector<std::string> rowDumpLines(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<std::string> out;
    const auto U=ptrAt(s,base+HudGlobal);const auto A=U?ptrAt(s,*U+HudActionSource):std::nullopt;
    if(!A){out.push_back("PROMPT row dump refused: the HUD action source is not reachable");return out;}
    const auto special=rd<int32_t>(s,*A+ActSpecialMode);
    out.push_back("PROMPT row dump A="+hex(*A)+" special(+0x220)="+(special?std::to_string(*special):std::string("unknown"))+(special&&*special?" (special mode: the row is refused)":""));
    for(int i=0;i<RowCount;++i){
        const uint64_t r=*A+RowsAt+RowStride*uint64_t(i);
        const auto act=rd<uint8_t>(s,r+RowActive);const auto av=rd<uint8_t>(s,r+RowAvailable);const auto tok=rd<uint32_t>(s,r+RowToken);const auto action=rd<uint32_t>(s,r+RowAction);const auto label=rd<uint32_t>(s,r+RowLabelAt);
        std::string line="PROMPT row dump row "+std::to_string(i)+" active="+(act?std::to_string(*act):std::string("unknown"))+" token="+hx(tok)+(tok&&*tok==ModToken?" (mine)":tok&&*tok==DetailsToken?" (mine details)":"")+" action="+un(action)+" label="+un(label);
        for(const uint64_t d:{uint64_t(RowDesc1),uint64_t(RowDesc2)}){
            const auto src=rd<uint8_t>(s,r+d);const auto fn=rd<uint32_t>(s,r+d+4);const auto st=rd<uint32_t>(s,r+d+8);
            line+=std::string(d==RowDesc1?" desc1":" desc2")+" source="+(src?std::to_string(*src):std::string("unknown"))+" function="+hx(fn)+" style="+un(st);}
        line+=" +28="+(act?std::to_string(*act):std::string("unknown"))+" +29="+(av?std::to_string(*av):std::string("unknown"));
        out.push_back(line);}
    return out;}

std::string patchHooks(const discovery::Sampler& s,mod::ImageBase B,uint64_t producer,uint64_t renderer,codepatch::Group& group){
    if(const auto why=checkRowSite(s,B);!why.empty())return why;
    if(const auto why=checkRowRenderer(s,B);!why.empty())return why;
    // The renderer's slot, the stub `mov rax, producer; jmp rax` in the padding, then the producer call's target.
    // the call's new rel32 between the places site and stub have in the running build (a mapped build may move them apart)
    const uint64_t stub=xboxRows(s)?B.only(XboxRowStub):B+RowStub;
    const auto rel=codepatch::rel32(B+RowSite+5,stub);if(!rel)return "the row stub is out of reach";std::string why;
    if(!group.apply({codepatch::slot("row update slot",B+RowUpdateSlot,renderer),
                     codepatch::code("row stub",stub,codepatch::jump(codepatch::Jump::Rax12,stub,producer)),
                     codepatch::code("row call",B+RowSite+1,codepatch::bytesOf(*rel))},why))return why;
    return {};
}
#ifdef _WIN32
namespace {
std::atomic<RowBoard*> hookBoard{nullptr};
const discovery::Sampler* hookSampler=nullptr;mod::ImageBase hookBase{};
RowShow hookShow;RowNative hookNative;bool hookInstalled=false;
using Producer=void(*)(void*);Producer hookProducer=nullptr;
using Renderer=void(*)(uint64_t,uint64_t);Renderer hookRenderer=nullptr;
RowRenderNative hookRenderNative;std::string renderRefusal;KeycapReport hookKeycaps;
ExtraKeycap hookExtraKey;KeycapNative hookKeyNative;std::mutex hookRenderMutex,hookProducerMutex;
RowGlyphs hookGlyphs;
void renderFunction(uint64_t logic,uint64_t context){
    std::lock_guard<std::mutex> lock(hookRenderMutex);
    hookGlyphs.restore(*hookSampler,hookBase,hookRenderNative);
    hookRenderer(logic,context);
    RowBoard* b=hookBoard.load(std::memory_order_acquire);if(!b)return;
    try{
        const auto rq=b->request();const auto pic=b->picture();
        if(!rq.on||!rq.vk||!pic.play||!pic.world)hookExtraKey.reset(hookKeyNative);
        else hookExtraKey.sync(*hookSampler,hookBase,pic.world,hookKeyNative);
        bool extraApplied=false;
        hookRenderNative.extraKey=[&]{const auto texture=hookExtraKey.step(*hookSampler,hookBase,pic.world,hookKeyNative,rowKey(rq.vk).value_or(0));extraApplied=pointerLike(texture);return texture;};
        const auto why=renderPair(*hookSampler,hookBase,logic,rq,pic,hookRenderNative,hookGlyphs,hookNative,
                                  [&]{hookRenderer(logic,context);});
        if(rq.strict)b->appearance({rq.gen,rq.on&&why.empty(),why});
        hookRenderNative.extraKey={};
        if(extraApplied&&why.empty())hookExtraKey.applied();
        std::vector<std::string> lines=hookExtraKey.reports();
        auto glyphLines=hookGlyphs.reports();lines.insert(lines.end(),glyphLines.begin(),glyphLines.end());
        const bool keycaps=b->keycapping();if(keycaps)hookKeycaps.again();
        if((rq.on||keycaps)&&pic.play&&pic.world){auto report=hookKeycaps.step(*hookSampler,hookBase);
            if(keycaps&&report.empty())report.push_back("PROMPT row keycaps refused: keyboard table not ready");
            lines.insert(lines.end(),report.begin(),report.end());}
        if(rq.on&&why!=renderRefusal)lines.push_back(why.empty()?"PROMPT row appearance applied":"PROMPT row appearance refused: "+why);
        renderRefusal=why;
        if(b->inspecting()){
            auto dump=rowElements(*hookSampler,hookBase,logic);lines.insert(lines.end(),dump.begin(),dump.end());
            lines.push_back("PROMPT row elements thread="+std::to_string(GetCurrentThreadId()));}
        if(!lines.empty())b->report(std::move(lines));
    }catch(...){}}
// What the game's producer callback runs: the producer, then the row.
void rowFunction(void* P){
    std::lock_guard<std::mutex> lock(hookProducerMutex);
    hookProducer(P);
    RowBoard* b=hookBoard.load(std::memory_order_acquire);if(!b)return;
    try{
        const RowRequest rq=b->request();
        if(!rq.on&&!hookShow.showing())return;
        hookShow.step(*hookSampler,hookBase,reinterpret_cast<uint64_t>(P),rq,b->picture(),hookNative,*b);
    }catch(...){}}
codepatch::Group& hookPatches(){static codepatch::Group g("hudrow");return g;}
}
std::vector<std::string> rowShutdown(){
    if(!hookInstalled)return {};
    std::vector<std::string> lines;
    hookBoard.store(nullptr,std::memory_order_release);
    {std::lock_guard<std::mutex> lock(hookProducerMutex);
        if(hookShow.showing())lines.push_back("PROMPT row stopped: asked off");
        const auto U=ptrAt(*hookSampler,hookBase+HudGlobal);
        const auto A=U?ptrAt(*hookSampler,*U+HudActionSource):std::nullopt;
        if(A)for(int i=0;i<RowCount;++i){const auto token=rd<uint32_t>(*hookSampler,*A+RowsAt+RowStride*uint64_t(i));
            if(token&&(*token==ModToken||*token==DetailsToken))hookNative.remove(*A,i);}
        hookShow=RowShow{};}
    if(std::string why;!hookPatches().restore(why))lines.push_back("PROMPT row hooks left in place: "+why);   // the original call first, then the padding and the slot
    hookInstalled=false;
    {std::lock_guard<std::mutex> lock(hookRenderMutex);
        hookGlyphs.restore(*hookSampler,hookBase,hookRenderNative);
        hookGlyphs.step(*hookSampler,hookBase,0,RowRequest{},RowPicture{},hookRenderNative);
        auto glyphLines=hookGlyphs.reports();lines.insert(lines.end(),glyphLines.begin(),glyphLines.end());hookExtraKey.reset(hookKeyNative);
        auto keyLines=hookExtraKey.reports();lines.insert(lines.end(),keyLines.begin(),keyLines.end());}
    Sleep(20);return lines;}   // a thread inside the hook leaves it before the module goes
RowHook rowHook(const discovery::Sampler& s){
    RowHook h;const mod::ImageBase B=s.base;
    h.install=[&s,B](RowBoard& board)->std::string{
        if(hookInstalled)return hookBoard.load(std::memory_order_acquire)==&board?std::string():"the HUD row hook has another owner";
        if(const std::string why=checkRowSite(s,B);!why.empty())return why;
        if(const std::string why=checkRowRenderer(s,B);!why.empty())return why;
        hookShow=RowShow{};hookSampler=&s;hookBase=B;hookProducer=reinterpret_cast<Producer>(B+RowProducer);
        hookKeycaps=KeycapReport{};
        hookGlyphs=RowGlyphs{};
        renderRefusal="not applied";
        hookKeyNative=KeycapNative{};hookRenderNative=RowRenderNative{};
        hookKeyNative.construct=[B](KeyEntry& entry,const std::array<uint32_t,4>& binding){
            reinterpret_cast<void(*)(void*,const void*)>(B+KeyEntryCtor)(entry.data(),binding.data());};
        if(onXbox(s)){
            xboxkeys::Calls calls;const uint64_t destroy=B.only(xboxKeyPlaces()[0].at),drop=B.only(xboxKeyPlaces()[1].at);
            calls.set=[B](uint64_t handle,uint64_t reference){return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(B+KeyHandleSet)(handle,reference);};
            calls.stop=[B](uint64_t handle){reinterpret_cast<void(*)(uint64_t,uint8_t)>(B+KeyHandleStop)(handle,0);};
            calls.destroy=[destroy](uint64_t handle){reinterpret_cast<void(*)(uint64_t)>(destroy)(handle);};
            calls.free=[drop](uint64_t handle){reinterpret_cast<void(*)(uint64_t,uint32_t)>(drop)(handle,KeyHandleSize);};
            hookKeyNative.update=[calls](KeyEntry& entry,uint64_t icon){xboxkeys::update(calls,entry,icon);};
            hookKeyNative.release=[calls](uint64_t* pair){xboxkeys::release(calls,pair);};
        }else{
        hookKeyNative.update=[B](KeyEntry& entry,uint64_t icon){reinterpret_cast<void(*)(void*,uint64_t)>(B+KeyEntryUpdate)(entry.data(),icon);};
        hookKeyNative.release=[B](uint64_t* pair){reinterpret_cast<void(*)(uint64_t*)>(B+KeyPairRelease)(pair);};}
        hookRenderer=reinterpret_cast<Renderer>(B+RowUpdate);
        hookRenderNative.text=[B](uint64_t e,const RowText& text){
            uint64_t handle=0;
            reinterpret_cast<void(*)(uint64_t*,const uint16_t*)>(B+StringCtor)(&handle,text.data());
            reinterpret_cast<void(*)(uint64_t,const uint64_t*)>(B+TextSet)(e,&handle);
            reinterpret_cast<void(*)(uint64_t*)>(B+StringRelease)(&handle);};
        hookRenderNative.nativeText=[B](uint64_t e,uint64_t str){reinterpret_cast<void(*)(uint64_t,uint64_t)>(B+TextSet)(e,str);};
        hookRenderNative.key=[&s,B](uint64_t manager,const std::array<uint32_t,4>& descriptor){
            const uint64_t entry=reinterpret_cast<uint64_t(*)(uint64_t,const uint32_t*,uint8_t)>(B+KeyLookup)(manager,descriptor.data(),0);
            return pointerLike(entry)?ptrAt(s,entry+0x18).value_or(0):0;};
        const uint64_t setImage=onXbox(s)?B+ImageTexture:B+ImageSet;
        hookRenderNative.image=[setImage](uint64_t e,uint64_t texture){reinterpret_cast<void(*)(uint64_t,uint64_t)>(setImage)(e,texture);};
        const auto fadeWritable=[](uint64_t e){
            MEMORY_BASIC_INFORMATION m{};const uint64_t at=e+FadeAt;
            return pointerLike(e)&&!(at&3)&&VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)&&m.State==MEM_COMMIT&&
                !(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))&&
                at+sizeof(Fade)<=reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize;};
        hookRenderNative.hideGlyph=[B,fadeWritable](uint64_t e){
            if(!fadeWritable(e))return false;
            reinterpret_cast<void(*)(uint64_t,uint8_t,float)>(B+FadeSet)(e,0,0.0f);return true;};
        hookRenderNative.restoreFade=[fadeWritable](uint64_t e,const Fade& fade){
            if(!fadeWritable(e))return false;
            std::memcpy(reinterpret_cast<void*>(e+FadeAt),fade.data(),sizeof fade);return true;};
        if(xboxRows(s)){
            hookNative.add=[](uint64_t A,int i,const Header& hd){xboxrows::add(reinterpret_cast<void*>(A),i,hd.data());};
            hookNative.available=[](uint64_t A,int i,uint8_t v){xboxrows::available(reinterpret_cast<void*>(A),i,v);};
            hookNative.executed=[](uint64_t A,int i,uint8_t v){xboxrows::executed(reinterpret_cast<void*>(A),i,v);};
            hookNative.feedback=[](uint64_t A,int i,uint8_t v){xboxrows::feedback(reinterpret_cast<void*>(A),i,v);};
            hookNative.progress=[](uint64_t A,int i,float v){xboxrows::progress(reinterpret_cast<void*>(A),i,v);};
            hookNative.remove=[](uint64_t A,int i){xboxrows::remove(reinterpret_cast<void*>(A),i);};
        }else{
        hookNative.add=[B](uint64_t A,int i,const Header& hd){reinterpret_cast<void(*)(void*,int,const void*)>(B+RowAdd)(reinterpret_cast<void*>(A),i,hd.data());};
        hookNative.available=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowAvail)(reinterpret_cast<void*>(A),i,v);};
        hookNative.executed=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowExec)(reinterpret_cast<void*>(A),i,v);};
        hookNative.feedback=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowFeedback)(reinterpret_cast<void*>(A),i,v);};
        hookNative.progress=[B](uint64_t A,int i,float v){reinterpret_cast<void(*)(void*,int,float)>(B+RowProgress)(reinterpret_cast<void*>(A),i,v);};
        hookNative.remove=[B](uint64_t A,int i){reinterpret_cast<void(*)(void*,int)>(B+RowRemove)(reinterpret_cast<void*>(A),i);};
        }
        hookBoard.store(&board,std::memory_order_release);
        if(const auto why=patchHooks(s,B,reinterpret_cast<uint64_t>(&rowFunction),reinterpret_cast<uint64_t>(&renderFunction),hookPatches());!why.empty()){
            hookBoard.store(nullptr,std::memory_order_release);
            return why;}
        hookInstalled=true;return {};};
    h.uninstall=[]{rowShutdown();};
    return h;}
#else
RowHook rowHook(const discovery::Sampler&){throw std::runtime_error("the HUD row needs Windows");}
std::vector<std::string> rowShutdown(){return {};}
#endif
}
