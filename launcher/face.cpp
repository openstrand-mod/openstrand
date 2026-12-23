#include "face.h"
#include "../mod/widefonts.h"
#include "../common/utf8.h"
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <numeric>
namespace launcher::face {
namespace {
constexpr ImU32 rgb(uint32_t v,float a=1){return ImU32(a*255.f+.5f)<<24|(v&0xff)<<16|(v&0xff00)|(v>>16&0xff);}
ImU32 fade(ImU32 c,float a){return (c&0xffffff)|ImU32(std::clamp(float(c>>24)*a,0.f,255.f))<<24;}
ImU32 mix(ImU32 a,ImU32 b,float t){ImU32 o=0;for(int s=0;s<32;s+=8){const float x=float((a>>s)&255),y=float((b>>s)&255);o|=ImU32(x+(y-x)*t+.5f)<<s;}return o;}
constexpr ImU32 Ink=rgb(0x06131A),Night=rgb(0x070B10),Deep=rgb(0x0B1219),Raised=rgb(0x141D26),Hair=rgb(0xCFE8F5,.10f),Text=rgb(0xF3F8FB),Soft=rgb(0xA9BAC6),Faint=rgb(0x73858F),Ice=rgb(0x8BE0FF),Sea=rgb(0x3FBFD4),Gold=rgb(0xFFCF5C),Good=rgb(0x8CE99A),Bad=rgb(0xFF7A78);
ImU32 toneOf(Tone t,ImU32 plain){return t==Tone::Good?Good:t==Tone::Warn?Gold:t==Tone::Bad?Bad:t==Tone::Dim?Soft:plain;}
constexpr float Body=16,Small=14,HeadingPx=20,TitlePx=30;   // as the letters look; Em makes ImGui's line height of them
constexpr float Em=1.17f;
struct Pen {
    ImDrawList* d;const Fonts& f;float k;double t;float dt;bool calm;
    static std::map<std::string,float>& eased(){static std::map<std::string,float> m;return m;}
    float ease(const std::string& id,float goal,float speed=14,float from=-1e9f) const {
        auto& m=eased();auto i=m.find(id);if(i==m.end())i=m.emplace(id,from>-1e8f?from:goal).first;
        i->second+=(goal-i->second)*(1-std::exp(-speed*dt));if(std::fabs(goal-i->second)<.002f)i->second=goal;return i->second;}
    ImVec2 measure(ImFont* font,float px,const std::string& s,float wrap=0) const {
        if(const auto* l=mod::widefonts::lines(font,px*Em*k,wrap,s))return font->CalcTextSizeA(px*Em*k,FLT_MAX,0,l->c_str(),l->c_str()+l->size());
        return font->CalcTextSizeA(px*(font==f.icons?1.f:Em)*k,FLT_MAX,wrap,s.c_str(),s.c_str()+s.size());}
    // Places and widths in pixels, sizes in points.
    void text(ImFont* font,float px,float x,float y,ImU32 c,const std::string& s,float align=0,float wrap=0) const {
        if(s.empty())return;if(align>0)x-=measure(font,px,s,wrap).x*align;
        if(const auto* l=mod::widefonts::lines(font,px*Em*k,wrap,s)){text(font,px,x,y,c,*l);return;}
        d->AddText(font,px*(font==f.icons?1.f:Em)*k,{std::floor(x),std::floor(y-(font==f.icons?0.f:px*(Em-1)*.5f*k))},c,s.c_str(),s.c_str()+s.size(),wrap);}
    std::string fit(ImFont* font,float px,std::string s,float most) const {
        if(measure(font,px,s).x<=most)return s;
        while(s.size()>1&&measure(font,px,s+"...").x>most){s=unicode::cut(s,s.size()-1);}
        return s+"...";}
    void box(float x,float y,float w,float h,ImU32 c,float r) const {d->AddRectFilled({x,y},{x+w,y+h},c,r*k);}
    void edge(float x,float y,float w,float h,ImU32 c,float r,float t_=1) const {d->AddRect({x,y},{x+w,y+h},c,r*k,0,t_);}
    void down(float x,float y,float w,float h,ImU32 a,ImU32 b) const {d->AddRectFilledMultiColor({x,y},{x+w,y+h},a,a,b,b);}
    // Light (or shadow) around a rounded box: rings of one mesh, so it fades without steps.
    void glow(float x,float y,float w,float h,float r,ImU32 c,float a) const {
        constexpr int Arc=8,N=4*(Arc+1),Rings=6;const float wide=(r>=12?32.f:15.f)*k,in=std::min({r*k,w/2,h/2});y+=2*k;const ImVec2 white=ImGui::GetFontTexUvWhitePixel();
        d->PrimReserve(N*(Rings-1)*6,N*Rings);const auto first=ImDrawIdx(d->_VtxCurrentIdx);
        const ImVec2 mid[4]={{x+w-in,y+in},{x+w-in,y+h-in},{x+in,y+h-in},{x+in,y+in}};
        for(int g=0;g<Rings;++g){const float s=float(g)/(Rings-1),o=g?wide*s*s*.35f+wide*s*.65f:-2*k,left=(1-s)*(1-s);const ImU32 col=fade(c,std::min(1.f,a*.36f*left));
            for(int q=0;q<4;++q)for(int i=0;i<=Arc;++i){const float an=(float(q)-1+float(i)/Arc)*1.5707963f;d->PrimWriteVtx({mid[q].x+std::cos(an)*(in+o-1),mid[q].y+std::sin(an)*(in+o-1)},white,col);}}
        for(int g=0;g+1<Rings;++g)for(int i=0;i<N;++i){const int j=(i+1)%N,A=g*N;for(int v:{A+i,A+j,A+N+j,A+i,A+N+j,A+N+i})d->PrimWriteIdx(ImDrawIdx(first+v));}}
    // A rounded box that goes from one colour to another downwards.
    void blend(float x,float y,float w,float h,ImU32 a,ImU32 b,float r) const {const int from=d->VtxBuffer.Size;box(x,y,w,h,rgb(0xFFFFFF),r);ImGui::ShadeVertsLinearColorGradientKeepAlpha(d,from,d->VtxBuffer.Size,{x,y},{x,y+h},a,b);}
    void icon(uint16_t i,float cx,float cy,float px,ImU32 c) const {
        if(!i)return;char u[4]={char(0xe0|i>>12),char(0x80|((i>>6)&63)),char(0x80|(i&63)),0};const auto m=measure(f.icons,px,u);d->AddText(f.icons,px*k,{std::floor(cx-m.x/2),std::floor(cy-m.y/2)},c,u);}
};
// ---- What moves behind everything: the lines of a map, and a strand now and then.
float land(float x,float y,float t){return std::sin(x*1.7f+t*.05f)+.8f*std::sin(y*2.3f-t*.04f+1.3f)+.6f*std::sin((x+y)*2.9f+t*.03f)+.45f*std::sin(x*5.1f-y*3.7f+t*.06f)+.3f*std::sin(y*7.3f+x*2.f);}
void contours(const Pen& p,float x,float y,float w,float h,ImU32 c,float t,float step=30){
    const int nx=std::max(2,int(w/(step*p.k))),ny=std::max(2,int(h/(step*p.k)));const float sx=w/float(nx),sy=h/float(ny);
    static std::vector<float> v;v.resize(size_t((nx+1)*(ny+1)));
    for(int j=0;j<=ny;++j)for(int i=0;i<=nx;++i)v[size_t(j*(nx+1)+i)]=land(float(i)*sx/(420*p.k),float(j)*sy/(420*p.k),t);
    for(int l=0;l<9;++l){const float level=-2.2f+float(l)*.52f;const ImU32 col=fade(c,l%3==0?1.f:.55f);const float th=(l%3==0?1.35f:1.f)*p.k;
        for(int j=0;j<ny;++j)for(int i=0;i<nx;++i){
            const float a=v[size_t(j*(nx+1)+i)]-level,b=v[size_t(j*(nx+1)+i+1)]-level,e=v[size_t((j+1)*(nx+1)+i+1)]-level,g=v[size_t((j+1)*(nx+1)+i)]-level;
            const int m=(a>0)|(b>0)<<1|(e>0)<<2|(g>0)<<3;if(m==0||m==15)continue;
            const float X=x+float(i)*sx,Y=y+float(j)*sy;
            const ImVec2 top{X+sx*a/(a-b),Y},right{X+sx,Y+sy*b/(b-e)},bottom{X+sx*g/(g-e),Y+sy},left{X,Y+sy*a/(a-g)};
            auto line=[&](ImVec2 u,ImVec2 z){p.d->AddLine(u,z,col,th);};
            switch(m){case 1:case 14:line(left,top);break;case 2:case 13:line(top,right);break;case 3:case 12:line(left,right);break;case 4:case 11:line(right,bottom);break;case 6:case 9:line(top,bottom);break;case 7:case 8:line(left,bottom);break;
                case 5:line(left,top);line(right,bottom);break;case 10:line(top,right);line(left,bottom);break;default:break;}}}
}
float hash(int n){const float s=std::sin(float(n)*127.1f)*43758.5453f;return s-std::floor(s);}
// The network of the large card: places, the strands between them, and something on its way along each. `lit`: how many shine (players).
void network(const Pen& p,float x,float y,float w,float h,int lit,float a){
    constexpr int N=15;ImVec2 q[N];const float t=float(p.t);
    for(int i=0;i<N;++i)q[i]={x+w*(.06f+.88f*hash(i*3+1))+std::sin(t*.35f+float(i)*1.9f)*5*p.k,y+h*(.10f+.78f*hash(i*7+2))+std::cos(t*.3f+float(i)*2.3f)*5*p.k};
    for(int i=0;i<N;++i)for(int j=i+1;j<N;++j){
        const float dx=q[i].x-q[j].x,dy=q[i].y-q[j].y,l=std::sqrt(dx*dx+dy*dy),most=w*.30f;if(l>most)continue;
        const float s=1-l/most;const ImVec2 m{(q[i].x+q[j].x)/2,(q[i].y+q[j].y)/2-l*.22f};p.d->AddBezierQuadratic(q[i],m,q[j],fade(Ice,a*.34f*s+.03f*a),1.3f*p.k);
        const float u=std::fmod(t*(.10f+.10f*hash(i*13+j))+hash(i+j*31),1.f),v=1-u;const ImVec2 b{v*v*q[i].x+2*v*u*m.x+u*u*q[j].x,v*v*q[i].y+2*v*u*m.y+u*u*q[j].y};
        p.d->AddCircleFilled(b,4.6f*p.k,fade(Ice,a*.12f*s));p.d->AddCircleFilled(b,1.9f*p.k,fade(Ice,a*(.35f+.65f*s)));}
    for(int i=0;i<N;++i){const bool on=i<lit;const float beat=.5f+.5f*std::sin(t*1.6f+float(i)*1.3f),r=(on?5.2f:3.4f)*p.k;const ImU32 c=on?Gold:Ice;
        for(int g=3;g>=1;--g)p.d->AddCircleFilled(q[i],r+float(g)*(3.2f+2.4f*beat)*p.k,fade(c,a*(on?.10f:.05f)));p.d->AddCircleFilled(q[i],r,fade(on?c:mix(Ice,Night,.35f),a));p.d->AddCircle(q[i],r+3.5f*p.k,fade(c,a*.35f),0,p.k);}
}
// ---- State the face keeps between frames: what is being typed, which drop-down is open.
struct Edit { std::string now,given;bool active=false; };
std::map<int,Edit>& edits(){static std::map<int,Edit> m;return m;}
std::vector<Act> acts;bool sent=false;int wanted=0;   // the field that gets the keyboard next
void act(Act a){acts.push_back(std::move(a));}
bool navSeen(){auto& g=*GImGui;return g.NavCursorVisible;}
int resize(ImGuiInputTextCallbackData* d){if(d->EventFlag==ImGuiInputTextFlags_CallbackResize){auto* s=static_cast<std::string*>(d->UserData);s->resize(size_t(d->BufTextLen));d->Buf=s->data();}return 0;}
struct Hit { bool hot=false,held=false,clicked=false,focus=false;float glow=0; };
Hit hit(const Pen& p,const char* what,int id,float x,float y,float w,float h,bool enabled=true){
    Hit r;ImGui::PushID(id);ImGui::SetCursorScreenPos({x,y});ImGui::BeginDisabled(!enabled);
    r.clicked=ImGui::InvisibleButton(what,{std::max(1.f,w),std::max(1.f,h)},ImGuiButtonFlags_EnableNav);r.hot=enabled&&ImGui::IsItemHovered();r.held=enabled&&ImGui::IsItemActive();r.focus=enabled&&ImGui::IsItemFocused()&&navSeen();
    ImGui::EndDisabled();if(r.hot)ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    char key[48];std::snprintf(key,sizeof key,"%s%d",what,id);r.glow=p.ease(key,r.held?1.35f:r.hot||r.focus?1.f:0.f,16,0);ImGui::PopID();return r;}
void ring(const Pen& p,const Hit& i,float x,float y,float w,float h,float r){if(i.focus)p.edge(x-3*p.k,y-3*p.k,w+6*p.k,h+6*p.k,Ice,r+3,2*p.k);}
bool padUsed(){return ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown,false);}
std::string helpNow;
void help(const Hit& i,const std::string& t){if((i.hot||i.focus)&&!t.empty())helpNow=t;}
bool button(const Pen& p,int id,float x,float y,float w,float h,const std::string& t,Is is,bool enabled,const std::string& tip={},uint16_t ic=0){
    const auto i=hit(p,"b",id,x,y,w,h,enabled);const float g=i.glow;const float up=i.held?p.k:0;y+=up;help(i,tip);
    if(is==Is::Primary&&enabled){
        p.glow(x,y,w,h,12,Sea,.8f+g*1.1f);const ImU32 a=mix(rgb(0x7FDDF0),rgb(0xA8EDFB),g*.7f),b=mix(rgb(0x3AB4CB),rgb(0x5CCFE2),g*.7f);
        p.blend(x,y,w,h,a,b,12);
        const float sweep=p.calm?-1:float(std::fmod(p.t*.22,1.));if(sweep>=0&&sweep<.35f){const float sx=x+(w+120*p.k)*sweep/.35f-60*p.k;p.d->PushClipRect({x+10*p.k,y},{x+w-10*p.k,y+h},true);p.d->AddQuadFilled({sx,y},{sx+34*p.k,y},{sx+10*p.k,y+h},{sx-24*p.k,y+h},rgb(0xFFFFFF,.13f));p.d->PopClipRect();}
    }else{const ImU32 c=is==Is::Danger?Bad:Ice;p.box(x,y,w,h,enabled?mix(Raised,mix(Raised,c,.16f),g):rgb(0x10171E),10);p.edge(x,y,w,h,enabled?mix(Hair,fade(c,.75f),std::min(1.f,g)):fade(Hair,.6f),10,p.k);}
    const ImU32 ink=!enabled?Faint:is==Is::Primary?Ink:is==Is::Danger?mix(Bad,Text,g*.3f):mix(rgb(0xDCE8EF),Text,g);ImFont* f=is==Is::Primary?p.f.bold:p.f.text;float px=is==Is::Primary?17.5f:Body;
    const float iw=ic?26*p.k:0;for(const float least=px*.8f;px>least&&p.measure(f,px,t).x>w-(px<16?14:24)*p.k-iw;)px-=.5f;   // a longer language: smaller letters before a cut word
    std::string s=p.fit(f,px,t,w-14*p.k-iw);const auto m=p.measure(f,px,s);const float tx=x+(w-m.x-iw)/2;if(ic)p.icon(ic,tx+9*p.k,y+h/2,17,ink);
    p.text(f,px,tx+iw,y+(h-m.y)/2,ink,s);ring(p,i,x,y,w,h,12);return i.clicked;}
void field(const Pen& p,const Node& n,float x,float y,float w,float h){
    auto& e=edits()[n.id];if(!e.active&&e.given!=n.text)e.now=e.given=n.text;else if(!e.active)e.now=n.text;
    ImGui::PushID(n.id);const bool was=e.active;const float g=p.ease("f"+std::to_string(n.id),was?1.f:0.f,16,0);
    if(g>.01f)p.glow(x,y,w,h,10,Sea,g*.7f);p.box(x,y,w,h,rgb(0x0C131A),10);p.edge(x,y,w,h,mix(rgb(0xCFE8F5,.16f),Ice,g),10,(1+g*.6f)*p.k);
    ImGui::SetCursorScreenPos({x,y});ImGui::PushFont(p.f.text,(n.lines?15:16)*Em*p.k);ImGui::PushStyleColor(ImGuiCol_FrameBg,0u);ImGui::PushStyleColor(ImGuiCol_Text,n.enabled?Text:Faint);ImGui::PushStyleColor(ImGuiCol_TextDisabled,Faint);
    ImGuiInputTextFlags f=ImGuiInputTextFlags_CallbackResize;if(n.number)f|=ImGuiInputTextFlags_CharsDecimal;if(n.is==Is::Text)f|=ImGuiInputTextFlags_ReadOnly;
    if(wanted==n.id&&n.enabled){ImGui::SetKeyboardFocusHere();wanted=0;}
    ImGui::BeginDisabled(!n.enabled);bool changed=false;e.now.reserve(e.now.size()+1);
    if(n.lines){ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(12*p.k,10*p.k));changed=ImGui::InputTextMultiline("##t",e.now.data(),e.now.capacity()+1,{w,h},f|ImGuiInputTextFlags_WordWrap,resize,&e.now);ImGui::PopStyleVar();}
    else{ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(13*p.k,std::max(0.f,(h-ImGui::GetFontSize())/2)));ImGui::SetNextItemWidth(w);changed=ImGui::InputTextWithHint("##t",n.hint.c_str(),e.now.data(),e.now.capacity()+1,f,resize,&e.now);ImGui::PopStyleVar();}
    e.active=ImGui::IsItemActive();const bool focus=ImGui::IsItemFocused()&&navSeen(),hot=ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if((hot||e.active||focus)&&!n.help.empty())helpNow=n.help;if(focus&&!e.active)p.edge(x-3*p.k,y-3*p.k,w+6*p.k,h+6*p.k,Ice,13,2*p.k);
    if(focus&&n.is==Is::Field&&padUsed()){Act a;a.what=Act::Click;a.id=n.id;a.pad=true;act(a);}   // the launcher's own keyboard for a controller
    ImGui::EndDisabled();ImGui::PopStyleColor(3);ImGui::PopFont();
    if(was&&!n.lines&&n.is==Is::Field&&ImGui::IsKeyPressed(ImGuiKey_Enter,false))sent=true;
    if(changed&&n.is==Is::Field){if(n.most)e.now=n.bytes?unicode::cut(e.now,n.most):unicode::first(e.now,n.most);e.given=e.now;Act a;a.what=Act::Type;a.id=n.id;a.text=e.now;act(a);}
    ImGui::PopID();}
void combo(const Pen& p,const Node& n,float x,float y,float w,float h){
    const auto i=hit(p,"c",n.id,x,y,w,h,n.enabled);help(i,n.help);ImGui::PushID(n.id);
    p.box(x,y,w,h,mix(rgb(0x0F171F),rgb(0x182430),i.glow),10);p.edge(x,y,w,h,mix(rgb(0xCFE8F5,.16f),fade(Ice,.8f),std::min(1.f,i.glow)),10,p.k);
    const std::string now=n.selected>=0&&size_t(n.selected)<n.items.size()?n.items[size_t(n.selected)]:n.hint;const auto m=p.measure(p.f.text,Body,"X");
    p.text(p.f.text,Body,x+13*p.k,y+(h-m.y)/2,n.enabled?Text:Faint,p.fit(p.f.text,Body,now,w-52*p.k));p.icon(0xE70D,x+w-20*p.k,y+h/2,11,n.enabled?Soft:Faint);ring(p,i,x,y,w,h,10);
    if(i.clicked)ImGui::OpenPopup("##o");
    const float row=38*p.k,most=std::min(float(n.items.size())*row+16*p.k,9.5f*row);ImGui::SetNextWindowPos({x,y+h+6*p.k});ImGui::SetNextWindowSize({w,most});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(6*p.k,6*p.k));ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,12*p.k);ImGui::PushStyleColor(ImGuiCol_PopupBg,rgb(0x111A23,.99f));ImGui::PushStyleColor(ImGuiCol_Border,rgb(0x8BE0FF,.35f));
    if(ImGui::BeginPopup("##o")){const Pen q{ImGui::GetWindowDrawList(),p.f,p.k,p.t,p.dt,p.calm};if(ImGui::IsWindowAppearing()&&n.selected>0)ImGui::SetScrollY(std::max(0.f,float(n.selected)*row-most/2));
        for(size_t r=0;r<n.items.size();++r){const auto at=ImGui::GetCursorScreenPos();const float rw=ImGui::GetContentRegionAvail().x;const auto k=hit(q,"r",int(r)+n.id*1000,at.x,at.y,rw,row-2*p.k);
            const bool on=int(r)==n.selected;if(on||k.glow>.01f)q.box(at.x,at.y,rw,row-2*p.k,on?rgb(0x8BE0FF,.16f+.06f*k.glow):rgb(0xFFFFFF,.05f*k.glow),8);
            q.text(q.f.text,Body,at.x+11*p.k,at.y+(row-2*p.k-m.y)/2,on?Text:rgb(0xD3DFE7),q.fit(q.f.text,Body,n.items[r],rw-44*p.k));if(on)q.icon(0xE73E,at.x+rw-17*p.k,at.y+(row-2*p.k)/2,13,Ice);
            if(on&&ImGui::IsWindowAppearing())ImGui::SetItemDefaultFocus();
            ImGui::SetCursorScreenPos({at.x,at.y+row});if(k.clicked){Act a;a.what=Act::Pick;a.id=n.id;a.index=int(r);act(a);ImGui::CloseCurrentPopup();}}
        ImGui::Dummy({1,1});ImGui::EndPopup();}
    ImGui::PopStyleColor(2);ImGui::PopStyleVar(2);ImGui::PopID();}
void list(const Pen& p,const Node& n,float x,float y,float w,float h){
    p.box(x,y,w,h,rgb(0x0A1016,.92f),12);p.edge(x,y,w,h,rgb(0xCFE8F5,.13f),12,p.k);ImGui::PushID(n.id);ImGui::SetCursorScreenPos({x+5*p.k,y+5*p.k});
    if(ImGui::BeginChild("##l",{w-10*p.k,h-10*p.k},ImGuiChildFlags_NavFlattened,ImGuiWindowFlags_NoBackground)){const Pen q{ImGui::GetWindowDrawList(),p.f,p.k,p.t,p.dt,p.calm};const float row=34*p.k;const auto m=q.measure(q.f.text,Body,"X");
        if(n.items.empty())q.text(q.f.text,Body,x+w/2,y+h/2-m.y/2,Faint,n.hint.empty()?say("Nothing here yet"):n.hint,.5f);
        for(size_t r=0;r<n.items.size();++r){const auto at=ImGui::GetCursorScreenPos();const float rw=ImGui::GetContentRegionAvail().x;
            if(!ImGui::IsRectVisible({at.x,at.y},{at.x+rw,at.y+row})&&int(r)!=n.selected){ImGui::Dummy({rw,row});ImGui::SetCursorScreenPos({at.x,at.y+row});continue;}
            const auto k=hit(q,"r",int(r),at.x,at.y,rw,row-2*p.k,n.enabled);const bool on=n.many?std::find(n.chosen.begin(),n.chosen.end(),int(r))!=n.chosen.end():int(r)==n.selected;
            if(on||k.glow>.01f)q.box(at.x,at.y,rw,row-2*p.k,on?rgb(0x8BE0FF,.17f):rgb(0xFFFFFF,.045f*k.glow),8);if(on)q.box(at.x+3*p.k,at.y+8*p.k,3*p.k,row-18*p.k,Ice,2);
            {const auto& s=n.items[r];float left=at.x+13*p.k;const float end=at.x+rw-7*p.k,ty=at.y+(row-2*p.k-m.y)/2;   // its first cell, then the others behind it
             for(size_t from=0;from<=s.size()&&left<end;){const size_t e=std::min(s.find(" | ",from),s.size());const auto t=q.fit(q.f.text,Body,s.substr(from,e-from),end-left);
                if(from){q.d->AddCircleFilled({left+8*p.k,at.y+(row-2*p.k)/2},1.6f*p.k,Faint);left+=16*p.k;}
                q.text(q.f.text,Body,left,ty,from?rgb(0x9FB0BB):on?Text:rgb(0xCBD8E0),q.fit(q.f.text,Body,t,end-left));left+=q.measure(q.f.text,Body,t).x+8*p.k;from=e+3;}}
            help(k,n.help);
            if(k.clicked){Act a;a.what=Act::Choose;a.id=n.id;a.index=int(r);if(n.many){a.rows=n.chosen;auto it=std::find(a.rows.begin(),a.rows.end(),int(r));if(it==a.rows.end())a.rows.push_back(int(r));else a.rows.erase(it);}act(a);}
            ImGui::SetCursorScreenPos({at.x,at.y+row});}
        ImGui::Dummy({1,1});}
    ImGui::EndChild();ImGui::PopID();}
void card(const Pen& p,const Node& n,float x,float y,float w,float h){
    const auto i=hit(p,"k",n.id,x,y,w,h,n.enabled);help(i,n.help);const float on=p.ease("on"+std::to_string(n.id),n.checked?1.f:0.f,14),g=std::min(1.f,i.glow);y-=g*2*p.k;
    if(on>.01f||g>.01f)p.glow(x,y,w,h,14,on>g?Sea:rgb(0),std::max(on*.55f,g*1.3f));
    p.box(x,y,w,h,mix(mix(rgb(0x111921),rgb(0x17222C),g),rgb(0x14323C),on),14);p.edge(x,y,w,h,mix(mix(Hair,fade(Ice,.5f),g),Ice,on),14,(1+on*.8f)*p.k);
    const float pad=20*p.k;float tx=x+pad,top=y;if(n.icon){p.box(x+pad,y+(h-46*p.k)/2,46*p.k,46*p.k,rgb(0x8BE0FF,.13f),12);p.icon(n.icon,x+pad+23*p.k,y+h/2,23,Ice);tx+=64*p.k;}
    const float dotW=n.checked?26*p.k:0,wrap=x+w-pad-tx;const auto sm=n.sub.empty()?ImVec2(0,0):p.measure(p.f.text,15,n.sub,wrap);const float all=26*p.k+sm.y;top+=std::max(10*p.k,(h-all)/2);
    p.text(p.f.bold,18.5f,tx,top,Text,p.fit(p.f.bold,18.5f,n.text,wrap-dotW));p.text(p.f.text,15,tx,top+27*p.k,mix(Soft,rgb(0xD5E6EE),on),n.sub,0,wrap);
    if(on>.01f){p.d->AddCircleFilled({x+w-22*p.k,y+22*p.k},10*p.k,fade(Ice,on));p.icon(0xE73E,x+w-22*p.k,y+22*p.k,11,fade(Ink,on));}
    else if(!n.tag.empty()){const float tw=p.measure(p.f.bold,12.5f,n.tag).x+18*p.k;p.box(x+w-tw-12*p.k,y+12*p.k,tw,22*p.k,rgb(0x8BE0FF,.15f),11);p.text(p.f.bold,12.5f,x+w-12*p.k-tw/2,y+14.5f*p.k,Ice,n.tag,.5f);}
    ring(p,i,x,y,w,h,14);if(i.clicked){Act a;a.what=Act::Click;a.id=n.id;act(a);}}
void check(const Pen& p,const Node& n,float x,float y,float w,float h){
    const auto i=hit(p,"x",n.id,x,y,w,h,n.enabled);help(i,n.help);const float on=p.ease("on"+std::to_string(n.id),n.checked?1.f:0.f,18),g=std::min(1.f,i.glow);
    // A switch, or a ring for one of several. "(New - please test)" and the like go behind the words, small.
    std::string words=n.text,tag;if(const auto at=words.rfind("  (");at!=std::string::npos&&words.back()==')'){tag=words.substr(at+3,words.size()-at-4);words.resize(at);}
    else if(const std::string open="\xef\xbc\x88",shut="\xef\xbc\x89";words.size()>6&&words.compare(words.size()-3,3,shut)==0)if(const auto w=words.rfind(open);w!=std::string::npos){   // with the brackets of Chinese and Japanese
        const auto t=words.substr(w+3,words.size()-w-6);if(t==say("New \xe2\x80\x94 please test")||t==say("In development \xe2\x80\x94 not ready for testing")){tag=t;words.resize(w);while(!words.empty()&&(words.back()==' '||(words.size()>2&&words.compare(words.size()-3,3,"\xe3\x80\x80")==0)))words.resize(words.size()-(words.back()==' '?1:3));}}
    const float sw=(n.is==Is::Radio?22:42)*p.k,sh=22*p.k,sy=y+3*p.k;
    if(n.is==Is::Radio){p.d->AddCircle({x+11*p.k,sy+11*p.k},9.5f*p.k,mix(mix(Faint,Soft,g),Ice,on),0,2*p.k);p.d->AddCircleFilled({x+11*p.k,sy+11*p.k},5*p.k*on,Ice);}
    else{if(on>.01f)p.glow(x,sy,sw,sh,11,Sea,on*.4f);p.box(x,sy,sw,sh,mix(mix(rgb(0x26323D),rgb(0x31404D),g),Sea,on),11);p.d->AddCircleFilled({x+11*p.k+on*(sw-22*p.k),sy+11*p.k},8*p.k,mix(rgb(0xB9C7D1),rgb(0xFFFFFF),on));}
    const float tx=x+sw+13*p.k,wrap=x+w-tx;const ImU32 ink=!n.enabled?Faint:mix(rgb(0xDCE7EE),Text,std::max(on,g));const auto m=p.measure(p.f.text,Body,words,wrap);p.text(p.f.text,Body,tx,y+3*p.k,ink,words,0,wrap);
    if(!tag.empty()){const bool fresh=tag==say("New \xe2\x80\x94 please test"),made=tag==say("In development \xe2\x80\x94 not ready for testing");const std::string t=fresh?say("New"):made?say("In development"):tag;const float tw=p.measure(p.f.bold,12,t).x+16*p.k;
        if(m.y<24*p.k&&tx+m.x+tw+14*p.k<x+w){const float bx=tx+m.x+11*p.k;p.box(bx,y+4*p.k,tw,20*p.k,fresh?rgb(0x8CE99A,.15f):rgb(0xFFCF5C,.13f),10);p.text(p.f.bold,12,bx+tw/2,y+6*p.k,fresh?Good:Gold,t,.5f);}}
    ring(p,i,x-4*p.k,y,std::min(w,sw+m.x+24*p.k),h,8);if(i.clicked){Act a;a.what=Act::Click;a.id=n.id;act(a);}}
void node(const Pen& p,const Node& n,float ox,float oy,float right){
    const float x=ox+n.at.x*p.k,y=oy+n.at.y*p.k,w=n.at.w*p.k,h=n.at.h*p.k;auto click=[&]{Act a;a.what=Act::Click;a.id=n.id;act(a);};
    switch(n.is){
    case Is::Title:p.text(p.f.bold,TitlePx,x,y-4*p.k,Text,n.text);break;
    case Is::Heading:{p.text(p.f.bold,HeadingPx,x,y-1*p.k,Text,n.text);const float tw=p.measure(p.f.bold,HeadingPx,n.text).x;p.d->AddRectFilledMultiColor({x+tw+16*p.k,y+13*p.k},{right,y+14*p.k},rgb(0x8BE0FF,.35f),rgb(0x8BE0FF,0),rgb(0x8BE0FF,0),rgb(0x8BE0FF,.35f));break;}
    case Is::Label:p.text(p.f.text,Body,x,y,toneOf(n.tone,rgb(0xDCE7EE)),n.text,0,w);break;
    case Is::Caption:p.text(p.f.text,Small,x,y,toneOf(n.tone,Soft),n.text,0,w);break;
    case Is::Back:{const auto i=hit(p,"b",n.id,x-6*p.k,y-4*p.k,96*p.k,32*p.k);p.icon(0xE72B,x+9*p.k-i.glow*3*p.k,y+12*p.k,15,mix(Ice,Text,i.glow*.6f));p.text(p.f.text,Body,x+26*p.k,y+1*p.k,mix(Ice,Text,i.glow*.6f),say("Back"));ring(p,i,x-6*p.k,y-4*p.k,96*p.k,32*p.k,8);if(i.clicked)click();break;}
    case Is::Button:case Is::Primary:case Is::Danger:if(button(p,n.id,x,y,n.is==Is::Primary&&w>600*p.k?400*p.k:w,h,n.text,n.is,n.enabled,n.help))click();break;
    case Is::Tile:case Is::Card:card(p,n,x,y,w,h);break;
    case Is::Fact:p.box(x,y,42*p.k,42*p.k,rgb(0x8BE0FF,.13f),12);p.icon(n.icon,x+21*p.k,y+21*p.k,20,Ice);p.text(p.f.bold,17.5f,x+58*p.k,y-1*p.k,Text,n.text);p.text(p.f.text,15,x+58*p.k,y+24*p.k,Soft,n.sub,0,w-58*p.k);break;
    case Is::Check:case Is::Radio:check(p,n,x,y,w,h);break;
    case Is::Field:case Is::Text:field(p,n,x,y,w,h);break;
    case Is::Combo:combo(p,n,x,y,w,h);break;
    case Is::List:list(p,n,x,y,w,h);break;}
}
// ---- The first screen.
void home(const Pen& p,const Scene& s,float x,float y,float w,float h){
    const auto& m=s.home;if(m.modes.size()<4)return;
    if(!m.news.empty()){   // something to know first: a crash of the game, or what a new version brought
        const float bw=std::accumulate(m.answersTo.begin(),m.answersTo.end(),0.f,[&](float a,const Part& b){return a+p.measure(p.f.text,Body,b.name).x+44*p.k;}),wrap=w-bw-78*p.k;
        const auto nm=p.measure(p.f.text,15,m.news,wrap);const float nh=std::max(58*p.k,nm.y+26*p.k);p.box(x,y,w,nh,m.good?rgb(0x10262E,.92f):rgb(0x2A2413,.92f),14);p.edge(x,y,w,nh,m.good?rgb(0x8BE0FF,.45f):rgb(0xFFCF5C,.45f),14,p.k);p.icon(m.good?0xE734:0xE7BA,x+27*p.k,y+nh/2,19,m.good?Ice:Gold);
        p.text(p.f.text,15,x+52*p.k,y+(nh-nm.y)/2,m.good?rgb(0xD5EFF8):rgb(0xFBE9BE),m.news,0,wrap);float bx=x+w-12*p.k;
        for(size_t i=m.answersTo.size();i-->0;){const float one=p.measure(p.f.text,Body,m.answersTo[i].name).x+34*p.k;bx-=one;if(button(p,m.answersTo[i].id,bx,y+(nh-36*p.k)/2,one,36*p.k,m.answersTo[i].name,Is::Button,true)){Act a;a.what=Act::Click;a.id=m.answersTo[i].id;act(a);}bx-=10*p.k;}
        y+=nh+16*p.k;h-=nh+16*p.k;}
    const float gap=18*p.k,big=w*.585f,side=w-big-gap,foot=78*p.k,high=std::max(330*p.k,h-foot-gap);
    auto click=[&](int id){Act a;a.what=Act::Click;a.id=id;act(a);};
    {   // Play online: everyone in one world
        const auto& o=m.modes[0];const float dayX=x+256*p.k,dayW=big-286*p.k;Hit d;if(!m.day.empty())d=hit(p,"h",m.dayId,dayX,y+high-80*p.k,dayW,50*p.k);   // before the card: who comes first has the place
        const auto i=hit(p,"h",o.id,x,y,big,high);const float g=std::min(1.f,i.glow),yy=y-g*2*p.k;help(i,o.text);
        p.glow(x,yy,big,high,20,Sea,.35f+g*1.2f);p.box(x,yy,big,high,rgb(0x0C1A23),20);p.d->PushClipRect({x+2,yy+2},{x+big-2,yy+high-2},true);
        for(int r=9;r>0;--r)p.d->AddCircleFilled({x+big*.72f,yy+high*.30f},float(r)*high*.085f,rgb(0x1E6C84,.055f));
        contours(p,x,yy,big,high,rgb(0x8BE0FF,.065f+.03f*g),float(p.t)*1.6f,26);network(p,x+big*.18f,yy,big*.80f,high*.62f,std::max(0,std::min(m.players,15)),.85f+.15f*g);
        p.down(x,yy+high*.42f,big,high*.58f-22*p.k,rgb(0x081018,0),rgb(0x081018,.94f));p.d->PopClipRect();p.d->AddRectFilled({x+1,yy+high-22*p.k},{x+big-1,yy+high-1},rgb(0x081018,.94f),20*p.k,ImDrawFlags_RoundCornersBottom);p.edge(x,yy,big,high,mix(rgb(0x8BE0FF,.22f),rgb(0x8BE0FF,.8f),g),20,1.3f*p.k);
        const float pad=30*p.k,by=yy+high-pad-50*p.k;const ImU32 c=m.answers?Good:Gold;const std::string live=m.online.empty()?say("Looking at the server..."):m.online;
        {const std::string l=p.fit(p.f.bold,14,live,big-120*p.k);const float lw=p.measure(p.f.bold,14,l).x+38*p.k;p.box(x+pad,yy+pad,lw,30*p.k,rgb(0x06101A,.78f),15);const float beat=.55f+.45f*float(std::sin(p.t*2.6));p.d->AddCircleFilled({x+pad+17*p.k,yy+pad+15*p.k},7*p.k,fade(c,.25f*beat));p.d->AddCircleFilled({x+pad+17*p.k,yy+pad+15*p.k},4*p.k,c);p.text(p.f.bold,14,x+pad+29*p.k,yy+pad+6*p.k,mix(c,Text,.55f),l);}
        const auto sm=p.measure(p.f.text,17,o.text,big-2*pad);p.text(p.f.bold,40,x+pad,by-sm.y-70*p.k,Text,o.name);p.text(p.f.text,17,x+pad,by-sm.y-16*p.k,rgb(0xCFE0EA),o.text,0,big-2*pad);
        if(!m.day.empty()){   // the job of the day: one click, and it waits for him there
            const float dx=dayX,dw=dayW,e=std::min(1.f,d.glow);p.box(dx,by,dw,50*p.k,mix(rgb(0x8BE0FF,.09f),rgb(0x8BE0FF,.20f),e),12);p.edge(dx,by,dw,50*p.k,mix(rgb(0x8BE0FF,.20f),rgb(0x8BE0FF,.7f),e),12,p.k);
            p.icon(0xE734,dx+25*p.k,by+25*p.k,17,Gold);const float tx=dx+48*p.k,room=dw-60*p.k;p.text(p.f.text,13,tx,by+6*p.k,Soft,p.fit(p.f.text,13,m.dayBest,room));p.text(p.f.bold,16.5f,tx,by+22.5f*p.k,Text,p.fit(p.f.bold,16.5f,m.day,room));ring(p,d,dx,by,dw,50*p.k,12);if(d.clicked)click(m.dayId);}
        if(button(p,o.id+100000,x+pad,by,210*p.k,50*p.k,o.name,Is::Primary,true,o.text,0xE768)||i.clicked)click(o.id);ring(p,i,x,yy,big,high,20);}
    const size_t cards=std::min<size_t>(m.modes.size(),6);const float ch=(high-float(cards-2)*gap)/float(cards-1);for(size_t n=1;n<cards;++n){
        const auto& o=m.modes[n];const float cy=y+float(n-1)*(ch+gap),cx=x+big+gap;const auto i=hit(p,"h",o.id,cx,cy,side,ch);const float g=std::min(1.f,i.glow),yy=cy-g*2*p.k;help(i,o.text);
        if(g>.01f)p.glow(cx,yy,side,ch,18,Sea,g*.8f);p.box(cx,yy,side,ch,mix(rgb(0x111A22,.96f),rgb(0x17262F),g),18);p.edge(cx,yy,side,ch,mix(Hair,fade(Ice,.75f),g),18,p.k);
        p.d->PushClipRect({cx+1,yy+1},{cx+side-1,yy+ch-1},true);p.icon(o.icon,cx+side-34*p.k+g*6*p.k,yy+ch-26*p.k,96,rgb(0x8BE0FF,.05f+.04f*g));p.d->PopClipRect();
        const float ix=cx+24*p.k,s2=50*p.k,mid=yy+ch/2;p.box(ix,mid-s2/2,s2,s2,mix(rgb(0x8BE0FF,.12f),rgb(0x8BE0FF,.24f),g),14);p.icon(o.icon,ix+s2/2,mid,25,Ice);
        const float tx=ix+s2+20*p.k,wrap=cx+side-24*p.k-tx;const auto sm=p.measure(p.f.text,15.5f,o.text,wrap);const float top=mid-(30*p.k+sm.y)/2;p.text(p.f.bold,21,tx,top-2*p.k,Text,o.name);p.text(p.f.text,15.5f,tx,top+30*p.k,Soft,o.text,0,wrap);
        if(!o.tag.empty()){const float tw=p.measure(p.f.bold,12.5f,o.tag).x+18*p.k;p.box(cx+side-tw-14*p.k,yy+14*p.k,tw,22*p.k,rgb(0x8BE0FF,.15f),11);p.text(p.f.bold,12.5f,cx+side-14*p.k-tw/2,yy+16.5f*p.k,Ice,o.tag,.5f);}
        ring(p,i,cx,yy,side,ch,18);if(i.clicked)click(o.id);}
    {   // Who plays: the name, and the story his saves belong to
        const float fy=y+high+gap;p.box(x,fy,w,foot,rgb(0x0E161D,.92f),16);p.edge(x,fy,w,foot,Hair,16,p.k);const float r=23*p.k,cx=x+22*p.k+r,cy=fy+foot/2;
        for(int g=3;g>0;--g)p.d->AddCircleFilled({cx,cy},r+float(g)*3*p.k,rgb(0x3FBFD4,.05f));p.d->AddCircleFilled({cx,cy},r,rgb(0x16414D));p.d->AddCircle({cx,cy},r,rgb(0x8BE0FF,.6f),0,1.4f*p.k);
        std::string first;if(!m.name.empty())first=std::string(1,char(std::toupper(static_cast<unsigned char>(m.name[0]))));p.text(p.f.bold,21,cx,cy-14.5f*p.k,Text,first,.5f);
        p.text(p.f.text,13.5f,cx+r+18*p.k,fy+9*p.k,Soft,say("The name your friends see"));
        Node n;n.id=m.nameId;n.is=Is::Field;n.text=m.name;n.hint=say("Your name");n.most=32;n.bytes=true;field(p,n,cx+r+16*p.k,fy+30*p.k,236*p.k,37*p.k);
        const float sx=cx+r+282*p.k;p.d->AddLine({sx-16*p.k,fy+18*p.k},{sx-16*p.k,fy+foot-18*p.k},Hair,p.k);const float room=x+w-22*p.k-sx;p.text(p.f.text,13.5f,sx,fy+13*p.k,Soft,say("Your story"));p.text(p.f.text,Body,sx,fy+35*p.k,Text,p.fit(p.f.text,Body,m.story,room));}
}
// While the game runs.
void playing(const Pen& p,const Playing& m,float x,float y,float w,float h){
    p.glow(x,y,w,h,20,Sea,.5f);p.box(x,y,w,h,rgb(0x0C1A23),20);p.d->PushClipRect({x+2,y+2},{x+w-2,y+h-2},true);
    for(int r=9;r>0;--r)p.d->AddCircleFilled({x+w*.66f,y+h*.38f},float(r)*h*.09f,rgb(0x1E6C84,.055f));contours(p,x,y,w,h,rgb(0x8BE0FF,.07f),float(p.t)*1.6f,26);network(p,x+w*.30f,y,w*.68f,h*.74f,std::clamp(m.players,0,15),1);
    p.down(x,y+h*.38f,w,h*.62f-22*p.k,rgb(0x081018,0),rgb(0x081018,.95f));p.d->PopClipRect();p.d->AddRectFilled({x+1,y+h-22*p.k},{x+w-1,y+h-1},rgb(0x081018,.95f),20*p.k,ImDrawFlags_RoundCornersBottom);p.edge(x,y,w,h,rgb(0x8BE0FF,.35f),20,1.3f*p.k);
    const float pad=34*p.k,by=y+h-pad-48*p.k,room=w*.72f;float up=by-20*p.k;
    if(!m.link.empty()){const auto lm=p.measure(p.f.text,15,m.link,room);up-=lm.y;p.text(p.f.text,15,x+pad,up,Gold,m.link,0,room);up-=12*p.k;}
    const auto tm=p.measure(p.f.text,17,m.text,room);up-=tm.y;p.text(p.f.text,17,x+pad,up,rgb(0xCFE0EA),m.text,0,room);p.text(p.f.bold,38,x+pad,up-54*p.k,Text,m.title);
    float bx=x+pad;for(size_t i=0;i<m.does.size();++i){const float bw=std::max(150*p.k,p.measure(i?p.f.text:p.f.bold,17.5f,m.does[i].name).x+52*p.k);if(button(p,m.does[i].id,bx,by,bw,48*p.k,m.does[i].name,i?Is::Button:Is::Primary,true)){Act a;a.what=Act::Click;a.id=m.does[i].id;act(a);}bx+=bw+12*p.k;}
}
// The mark: strands meeting over a horizon.
void mark(const Pen& o,float cx,float cy,float size){
    const Pen p{o.d,o.f,o.k*size,o.t,o.dt,o.calm};
    const float r=27*p.k;for(int g=4;g>0;--g)p.d->AddCircleFilled({cx,cy},r+float(g)*6*p.k,rgb(0x3FBFD4,.022f));p.d->PathArcTo({cx,cy},r,3.1416f,6.2832f,40);p.d->PathStroke(rgb(0xEAF6FC),0,1.8f*p.k);
        const ImVec2 hill[]={{cx-37*p.k,cy+9*p.k},{cx-21*p.k,cy-1*p.k},{cx-13*p.k,cy+3*p.k},{cx,cy-15*p.k},{cx+12*p.k,cy+2*p.k},{cx+20*p.k,cy-3*p.k},{cx+37*p.k,cy+9*p.k}};p.d->AddPolyline(hill,7,rgb(0xEAF6FC),0,1.8f*p.k);
        for(int i=-2;i<=2;++i){const float x=cx+float(i)*12*p.k,top=i==0?cy-34*p.k:cy+9*p.k,sway=std::sin(float(p.t)*.9f+float(i))*1.4f*p.k;p.d->AddLine({x,top},{x+sway,cy+(i%2?19:26)*p.k},rgb(0x8BE0FF,.75f),1.2f*p.k);p.d->AddCircleFilled({x+sway,cy+(i%2?19:26)*p.k},1.7f*p.k,Ice);}
        p.text(p.f.bold,16.5f,cx,cy+38*p.k,Text,"O P E N S T R A N D",.5f);}
void rail(const Pen& p,const Scene& s,float h){
    const float w=Rail*p.k;p.d->AddRectFilledMultiColor({0,0},{w,h},rgb(0x0B131A,.97f),rgb(0x0B131A,.97f),rgb(0x070C11,.97f),rgb(0x070C11,.97f));p.d->AddLine({w,0},{w,h},Hair,p.k);
    mark(p,w/2,62*p.k,1);
    float y=158*p.k;for(size_t i=0;i<s.tabs.size();++i){const auto& t=s.tabs[i];const float x=14*p.k,rw=w-28*p.k,rh=48*p.k;const auto k=hit(p,"t",int(i),x,y,rw,rh);const float on=p.ease("tab"+std::to_string(i),int(i)==s.tab?1.f:0.f,14),g=std::min(1.f,k.glow);
        p.box(x,y,rw,rh,mix(rgb(0xFFFFFF,.05f*g),rgb(0x8BE0FF,.15f),on),12);if(on>.01f)p.box(x,y+rh*.5f-11*p.k*on,3.5f*p.k,22*p.k*on,Ice,2);p.icon(t.icon,x+27*p.k,y+rh/2,19,mix(mix(Soft,Text,g),Ice,on));
        p.text(on>.5f?p.f.bold:p.f.text,16.5f,x+51*p.k,y+(rh-p.measure(p.f.text,16.5f,"X").y)/2,mix(mix(rgb(0xC4D2DB),Text,g),Text,on),t.name);ring(p,k,x,y,rw,rh,12);
        if(k.clicked){Act a;a.what=Act::Tab;a.index=int(i);act(a);}y+=rh+6*p.k;}
    if(!s.update.empty()){const float bh=66*p.k,by=h-(s.tongue.empty()?48:88)*p.k-bh;const auto k=hit(p,"u",1,14*p.k,by,w-28*p.k,bh);p.box(14*p.k,by,w-28*p.k,bh,mix(rgb(0x2A2413),rgb(0x3B3219),k.glow),12);p.edge(14*p.k,by,w-28*p.k,bh,rgb(0xFFCF5C,.45f),12,p.k);
        p.icon(0xE896,33*p.k,by+bh/2,17,Gold);p.text(p.f.bold,14.5f,50*p.k,by+13*p.k,Gold,say("Update ready"));p.text(p.f.text,13.5f,50*p.k,by+34*p.k,Soft,p.fit(p.f.text,13.5f,s.update,w-74*p.k));if(k.clicked){Act a;a.what=Act::Update;act(a);}}
    // The language, by a globe and its own name: found by who cannot read the one that is on.
    if(!s.tongue.empty()){const float tw=p.measure(p.f.text,14,s.tongue).x,bw=std::min(w-28*p.k,tw+58*p.k),bh=32*p.k,bx=(w-bw)/2,by=h-74*p.k;const auto k=hit(p,"g",1,bx,by,bw,bh);const float g=std::min(1.f,k.glow);
        p.box(bx,by,bw,bh,rgb(0xFFFFFF,.03f+.06f*g),16);p.icon(0xE774,bx+19*p.k,by+bh/2,14,mix(Faint,Ice,g));p.text(p.f.text,14,bx+36*p.k,by+(bh-p.measure(p.f.text,14,"X").y)/2,mix(Soft,Text,g),s.tongue);ring(p,k,bx,by,bw,bh,16);
        if(k.clicked){Act a;a.what=Act::Tongue;act(a);}}
    p.text(p.f.text,12.5f,w/2,h-30*p.k,Faint,s.version,.5f);}
void backdrop(const Pen& p,float w,float h,float strength){
    p.d->AddRectFilledMultiColor({0,0},{w,h},rgb(0x0C151D),rgb(0x0A1118),Night,Night);
    contours(p,Rail*p.k,0,w-Rail*p.k,h,rgb(0x8BE0FF,.042f*strength),float(p.t),34);
    p.d->AddRectFilledMultiColor({Rail*p.k,h*.45f},{w,h},rgb(0x070B10,0),rgb(0x070B10,0),rgb(0x070B10,.9f),rgb(0x070B10,.9f));}
void begin(const char* name,float x,float y,float w,float h,ImGuiWindowFlags f=0){
    ImGui::SetNextWindowPos({x,y});ImGui::SetNextWindowSize({w,h});ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::Begin(name,nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|f);ImGui::PopStyleVar();}
// Room that hidden controls leave: a gap between rows is never more than a small one, and the first row is at the top. Rows whose buttons
// differ a little in height become one height. Gives how high it all is then.
float close(std::vector<Node>& nodes){
    std::vector<Node*> by;for(auto& n:nodes)by.push_back(&n);std::stable_sort(by.begin(),by.end(),[](auto a,auto b){return a->at.y<b->at.y;});
    auto plain=[](const Node& n){return n.is==Is::Button||n.is==Is::Primary||n.is==Is::Danger;};
    for(auto a:by)for(auto b:by)if(plain(*a)&&plain(*b)&&std::fabs(a->at.y-b->at.y)<9&&std::fabs(a->at.h-b->at.h)<9){const float y=std::min(a->at.y,b->at.y),l=std::max(a->at.y+a->at.h,b->at.y+b->at.h);a->at.y=b->at.y=y;a->at.h=b->at.h=std::min(l-y,std::max(a->at.h,b->at.h));}
    float low=0,off=0;bool any=false;for(auto n:by){const float most=n->is==Is::Heading?30.f:22.f,gap=n->at.y-(any?low:0);if(gap>(any?most:0))off+=gap-(any?most:0);low=std::max(low,n->at.y+n->at.h);any=true;n->at.y-=off;}
    return low-off;}
// The nodes of a page or a window, in a part that scrolls when they need more room.
void body(const Pen& p,const View& v,float x,float y,float w,float h,const char* name,int skip=0){
    float low=0;for(auto& n:v.nodes)low=std::max(low,(n.at.y+n.at.h)*p.k);
    const float room=26*p.k,above=std::min(14*p.k,room);
    ImGui::SetCursorScreenPos({x-room,y-above});
    if(ImGui::BeginChild(name,{w+2*room,h+above},ImGuiChildFlags_NavFlattened,ImGuiWindowFlags_NoBackground)){
        const auto o=ImGui::GetCursorScreenPos();const Pen q{ImGui::GetWindowDrawList(),p.f,p.k,p.t,p.dt,p.calm};
        for(auto& n:v.nodes)if(!skip||n.id!=skip)node(q,n,o.x+room,o.y+above,o.x+room+w);
        ImGui::SetCursorScreenPos({o.x,o.y});ImGui::Dummy({1,low+above+24*p.k});}
    ImGui::EndChild();}
// A question or a message, over everything.
void question(const Pen& p,const Box& b,float w,float h){
    const float k=p.k,dt=p.dt;const auto& f=p.f;
        const float a=p.ease("box"+b.text,1,14,0),bw=std::min(w-60*k,560*k),pad=30*k;begin("##box",0,0,w,h);if(ImGui::IsWindowAppearing())ImGui::SetWindowFocus();
        const Pen q{ImGui::GetWindowDrawList(),f,k,p.t,dt,p.calm};const auto m=q.measure(p.f.text,Body,b.text,bw-2*pad);const float most=h-240*k,th=std::min(m.y,most),bh=th+158*k,bx=(w-bw)/2,by=(h-bh)/2+(1-a)*18*k;
        q.d->AddRectFilled({0,0},{w,h},rgb(0x03060A,.7f*a));q.glow(bx,by,bw,bh,20,rgb(0),2.4f*a);q.box(bx,by,bw,bh,rgb(0x0F1821),20);const ImU32 c=toneOf(b.tone,Ice);q.edge(bx,by,bw,bh,fade(c,.45f),20,1.3f*k);
        q.d->AddCircleFilled({bx+pad+14*k,by+39*k},17*k,fade(c,.16f));q.icon(b.tone==Tone::Bad?0xEA39:b.tone==Tone::Warn?0xE7BA:b.no.empty()?0xE946:0xE897,bx+pad+14*k,by+39*k,17,c);q.text(p.f.bold,21,bx+pad+44*k,by+25*k,Text,q.fit(p.f.bold,21,b.title,bw-pad*2-44*k));
        ImGui::SetCursorScreenPos({bx+pad,by+72*k});if(ImGui::BeginChild("##t",{bw-2*pad+12*k,th+4*k},0,ImGuiWindowFlags_NoBackground)){const auto o=ImGui::GetCursorScreenPos();const Pen r{ImGui::GetWindowDrawList(),f,k,p.t,dt,p.calm};r.text(p.f.text,Body,o.x,o.y,rgb(0xD3E0E8),b.text,0,bw-2*pad);ImGui::Dummy({1,m.y});}ImGui::EndChild();
        const float yw=std::max(130*k,q.measure(p.f.bold,17.5f,b.yes).x+50*k),ny=by+bh-62*k;float rx=bx+bw-pad-yw;
        if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
        const bool enter=ImGui::IsKeyPressed(ImGuiKey_Enter,false)&&!navSeen(),careful=b.careful&&!b.no.empty();if(button(q,900002,rx,ny,yw,42*k,b.yes,careful?Is::Danger:Is::Primary,true)||(enter&&!careful)){Act x_;x_.what=Act::Yes;act(x_);}
        if(!b.no.empty()){const float nw=std::max(110*k,q.measure(p.f.text,Body,b.no).x+44*k);rx-=nw+12*k;if(button(q,900003,rx,ny,nw,42*k,b.no,careful?Is::Primary:Is::Button,true)||(enter&&careful)){Act x_;x_.what=Act::No;act(x_);}}
        if(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false)){Act x_;x_.what=b.no.empty()?Act::Yes:Act::No;act(x_);}
        ImGui::End();}
}
void widen(const Fonts& f,const std::string& folder,unsigned scripts,unsigned& have,const std::string& code){mod::widefonts::add(f.text,f.bold,folder,scripts,have,code);}
Fonts fonts(const std::string& folder){
    auto& io=ImGui::GetIO();Fonts f;auto load=[&](std::initializer_list<const char*> names)->ImFont*{for(auto n:names){const auto path=folder+n;FILE* x=std::fopen(path.c_str(),"rb");if(!x)continue;std::fclose(x);if(auto* got=io.Fonts->AddFontFromFileTTF(path.c_str(),20))return got;}return nullptr;};
    f.text=load({"segoeui.ttf"});if(!f.text)f.text=io.Fonts->AddFontDefault();
    f.bold=load({"seguisb.ttf","segoeuib.ttf"});if(!f.bold)f.bold=f.text;
    f.icons=load({"SegoeIcons.ttf","segmdl2.ttf"});if(!f.icons)f.icons=f.text;
    return f;}
void style(float k){
    auto& s=ImGui::GetStyle();s=ImGuiStyle();s.WindowBorderSize=0;s.FrameRounding=10*k;s.FrameBorderSize=0;s.ScrollbarSize=9*k;s.ScrollbarRounding=5*k;s.GrabRounding=5*k;s.ItemSpacing={0,0};s.PopupBorderSize=1;s.DisabledAlpha=1;
    auto c=[&](ImGuiCol i,ImU32 v){s.Colors[i]=ImGui::ColorConvertU32ToFloat4(v);};
    c(ImGuiCol_ScrollbarBg,0);c(ImGuiCol_ScrollbarGrab,rgb(0x8FA3B0,.28f));c(ImGuiCol_ScrollbarGrabHovered,rgb(0x8BE0FF,.55f));c(ImGuiCol_ScrollbarGrabActive,Ice);c(ImGuiCol_TextSelectedBg,rgb(0x3FBFD4,.45f));c(ImGuiCol_NavCursor,0);c(ImGuiCol_InputTextCursor,Ice);c(ImGuiCol_ModalWindowDimBg,0);c(ImGuiCol_ChildBg,0);}
Size content(float w,float h,bool parts){return {w-Rail-2*Edge,h-Head-Foot-(parts?PartsHigh:0)};}
std::vector<Act> draw(const Scene& s,const Fonts& f,float w,float h,float k,double seconds){
    static double last=0;const float dt=float(std::clamp(seconds-last,0.,.1));last=seconds;acts.clear();helpNow.clear();sent=false;
    begin("##main",0,0,w,h,ImGuiWindowFlags_NoBringToFrontOnFocus|(s.over.empty()&&!s.box.on?0:ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoNav));
    Pen p{ImGui::GetWindowDrawList(),f,k,s.calm?0.:seconds,dt,s.calm};
    backdrop(p,w,h,s.home.on?.7f:1.f);rail(p,s,h);
    const float x=(Rail+Edge)*k,cw=w-(Rail+2*Edge)*k;float y=Head*k;
    static std::string key;static double since=0;{const std::string now=std::to_string(s.tab)+s.page.title+(s.home.on?"h":"")+(s.playing.on?"p":"");if(s.focus)wanted=s.focus;if(now!=key){key=now;since=seconds;}}
    const float in=s.calm?1:float(std::clamp((seconds-since)/.28,0.,1.)),rise=(1-in)*(1-in)*16*k;
    if(s.playing.on)playing(p,s.playing,x,34*k+rise,cw,h-34*k-Foot*k);
    else if(s.home.on){p.text(f.bold,TitlePx,x,30*k+rise,Text,s.page.title);home(p,s,x,y+rise,cw,h-y-Foot*k);}
    else{
        int title=0;std::string t=s.page.title;for(auto& n:s.page.nodes)if(n.is==Is::Title){title=n.id;if(!n.text.empty())t=n.text;break;}
        float tx=x;for(auto& n:s.page.nodes)if(n.is==Is::Back){Node b=n;b.at={0,0,96,26};const auto i=hit(p,"b",n.id,x-4*k,29*k,40*k,40*k);p.box(x-4*k,29*k,40*k,40*k,mix(rgb(0x141D26),rgb(0x1E2F3A),i.glow),12);p.edge(x-4*k,29*k,40*k,40*k,mix(Hair,fade(Ice,.7f),std::min(1.f,i.glow)),12,k);p.icon(0xE72B,x+16*k-i.glow*2*k,49*k,17,mix(Ice,Text,i.glow*.5f));ring(p,i,x-4*k,29*k,40*k,40*k,12);if(i.clicked){Act a;a.what=Act::Click;a.id=n.id;act(a);}tx=x+52*k;}
        p.text(f.bold,TitlePx,tx,28*k,Text,t);
        if(!s.parts.empty()){float px=x;for(auto& a:s.parts){const float pw=p.measure(f.bold,15.5f,a.name).x+40*k,ph=38*k;const auto i=hit(p,"p",a.id,px,y,pw,ph);const float on=p.ease("part"+std::to_string(a.id),a.on?1.f:0.f,14),g=std::min(1.f,i.glow);
                p.box(px,y,pw,ph,mix(mix(rgb(0x121A22),rgb(0x1A2732),g),rgb(0x1B4652),on),19);p.edge(px,y,pw,ph,mix(Hair,fade(Ice,.85f),std::max(on,g*.6f)),19,k);p.text(a.on?f.bold:f.text,15.5f,px+pw/2,y+8.5f*k,mix(rgb(0xC9D6DF),Text,on),a.name,.5f);ring(p,i,px,y,pw,ph,19);
                if(i.clicked&&!a.on){Act c;c.what=Act::Part;c.id=a.id;act(c);}px+=pw+10*k;}
            y+=PartsHigh*k;}
        View shown=s.page;shown.nodes.erase(std::remove_if(shown.nodes.begin(),shown.nodes.end(),[&](const Node& n){return n.id==title||n.is==Is::Back;}),shown.nodes.end());
        close(shown.nodes);
        if(title&&!s.over.size()&&shown.nodes.size()<14){p.d->PushClipRect({Rail*k,0},{w,h},true);network(p,x+cw*.30f,h*.52f,cw*.74f,h*.46f,0,.30f*in);p.d->PopClipRect();}
        body(p,shown,x,y+rise,cw,h-y-Foot*k,("##page"+key).c_str());}
    const std::string tip=s.over.empty()&&!s.box.on?(helpNow.empty()?s.help:helpNow):std::string();
    if(!tip.empty()){const float a=p.ease("tip",1,8,0);p.text(f.text,13.5f,x,h-Foot*k+13*k,fade(Soft,a),p.fit(f.text,13.5f,tip,cw*2-80*k),0,cw);}
    ImGui::End();
    for(size_t i=0;i<s.over.size();++i){
        View v=s.over[i];v.h=close(v.nodes);const bool top=i+1==s.over.size()&&!s.box.on;const std::string id="##over"+std::to_string(i);const float a=p.ease(id+v.title,1,12,0);
        const float pw=std::min(w-40*k,(v.w+56)*k),ph=std::min(h-40*k,(v.h+118)*k),px=(w-pw)/2,py=(h-ph)/2+(1-a)*18*k;
        begin(id.c_str(),0,0,w,h,top?0:ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoNav);if(ImGui::IsWindowAppearing())ImGui::SetWindowFocus();
        const Pen q{ImGui::GetWindowDrawList(),f,k,p.t,dt,s.calm};q.d->AddRectFilled({0,0},{w,h},rgb(0x03060A,.66f*a));q.glow(px,py,pw,ph,20,rgb(0),2.4f*a);q.box(px,py,pw,ph,rgb(0x0D151D),20);q.edge(px,py,pw,ph,rgb(0x8BE0FF,.28f),20,1.2f*k);
        q.text(f.bold,23,px+28*k,py+22*k,Text,q.fit(f.bold,23,v.title,pw-110*k));
        {const auto c=hit(q,"x",900001,px+pw-56*k,py+18*k,38*k,38*k);q.box(px+pw-56*k,py+18*k,38*k,38*k,rgb(0xFFFFFF,.05f+.08f*c.glow),12);q.icon(0xE711,px+pw-37*k,py+37*k,13,mix(Soft,Text,c.glow));ring(q,c,px+pw-56*k,py+18*k,38*k,38*k,12);if(c.clicked||(top&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false))){Act x_;x_.what=Act::Close;act(x_);}}
        body(q,v,px+28*k,py+78*k,pw-56*k,ph-78*k-(helpNow.empty()?14:40)*k,"##b");
        if(!helpNow.empty())q.text(f.text,13.5f,px+28*k,py+ph-32*k,Soft,q.fit(f.text,13.5f,helpNow,pw-56*k));
        ImGui::End();}
    if(s.box.on)question(p,s.box,w,h);
    // Enter is the large button of what is in front, when no other thing has the keyboard's frame.
    if(!s.box.on&&!s.home.on&&acts.empty()&&(sent||(!navSeen()&&ImGui::IsKeyPressed(ImGuiKey_Enter,false)))&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)){
        const View& v=s.over.empty()?s.page:s.over.back();bool writing=false;for(auto& n:v.nodes)if(n.is==Is::Field&&n.lines&&edits()[n.id].active)writing=true;
        if(!writing)for(auto& n:v.nodes)if(n.is==Is::Primary&&n.enabled){Act a;a.what=Act::Click;a.id=n.id;act(a);break;}}
    return acts;}
// ---- Setup. One screen: the game it found, one large button, three choices.
std::vector<Act> drawSetup(const Setup& s,const Fonts& f,float w,float h,float k,double seconds){
    static double last=0;const float dt=float(std::clamp(seconds-last,0.,.1));last=seconds;acts.clear();helpNow.clear();sent=false;
    begin("##setup",0,0,w,h,ImGuiWindowFlags_NoBringToFrontOnFocus|(s.box.on?ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoNav:0));Pen p{ImGui::GetWindowDrawList(),f,k,seconds,dt,false};
    auto click=[&](int id){Act a;a.what=Act::Click;a.id=id;act(a);};const bool busy=s.stage==Setup::Looking||s.stage==Setup::Working;
    p.d->AddRectFilledMultiColor({0,0},{w,h},rgb(0x0C151D),rgb(0x0A1118),Night,Night);
    {   // The picture: places that light up as it goes
        const float pw=300*k;p.d->AddRectFilled({0,0},{pw,h},rgb(0x0C1A23));p.d->PushClipRect({0,0},{pw,h},true);for(int r=9;r>0;--r)p.d->AddCircleFilled({pw*.5f,h*.58f},float(r)*h*.07f,rgb(0x1E6C84,.055f));
        contours(p,0,0,pw,h,rgb(0x8BE0FF,.075f),float(p.t)*1.6f,24);const float lit=p.ease("lit",s.stage==Setup::Done?15.f:s.stage==Setup::Working?11.f:0.f,s.stage==Setup::Working?.8f:3.f,0);network(p,14*k,h*.30f,pw-28*k,h*.66f,int(lit+.5f),1);
        p.down(0,0,pw,h*.36f,rgb(0x081018,.85f),rgb(0x081018,0));p.d->PopClipRect();p.d->AddLine({pw,0},{pw,h},Hair,k);mark(p,pw/2,84*k,1.25f);
        p.text(f.text,13,pw/2,h-32*k,Faint,s.version.empty()?"":say("Version")+" "+s.version.substr(s.version[0]=='v'?1:0),.5f);}
    const float x=340*k,cw=w-x-40*k;static int was=-1;static double since=0;if(was!=int(s.stage)){was=int(s.stage);since=seconds;}
    const float in=float(std::clamp((seconds-since)/.32,0.,1.)),rise=(1-in)*(1-in)*16*k;
    if(s.stage==Setup::Done||s.stage==Setup::Working||s.stage==Setup::Looking){
        const float cx=x+cw/2,cy=h*.36f+rise,r=46*k;p.glow(cx-r,cy-r,2*r,2*r,46,Sea,.8f);p.d->AddCircleFilled({cx,cy},r,rgb(0x10222C));
        if(s.stage==Setup::Done){const float t=float(std::clamp((seconds-since)/.5,0.,1.));p.d->AddCircle({cx,cy},r,Ice,0,2.5f*k);const ImVec2 a{cx-19*k,cy+1*k},b{cx-5*k,cy+15*k},c{cx+20*k,cy-14*k};auto at=[](ImVec2 u,ImVec2 v,float q){return ImVec2(u.x+(v.x-u.x)*q,u.y+(v.y-u.y)*q);};
            const float one=std::min(1.f,t/.4f),two=std::max(0.f,(t-.4f)/.6f);p.d->PathLineTo(a);p.d->PathLineTo(at(a,b,one));if(two>0)p.d->PathLineTo(at(b,c,two));p.d->PathStroke(Ice,0,5*k);}
        else{p.d->AddCircle({cx,cy},r,rgb(0x8BE0FF,.18f),0,3*k);const float a=float(seconds)*3.4f,l=1.1f+.7f*std::sin(float(seconds)*2.1f);p.d->PathArcTo({cx,cy},r,a,a+l,32);p.d->PathStroke(Ice,0,3.4f*k);}
        p.text(f.bold,28,cx,cy+r+26*k,Text,s.title,.5f);
        const auto tm=p.measure(f.text,16,s.text,cw-40*k);p.text(f.text,16,cx-tm.x/2,cy+r+72*k,Soft,s.text,0,cw-40*k);
        if(s.stage==Setup::Done){const float bw=240*k;if(button(p,Setup::Primary,cx-bw/2,cy+r+96*k+tm.y,bw,52*k,s.primary,Is::Primary,true,{},0xE768)||(!s.box.on&&!navSeen()&&ImGui::IsKeyPressed(ImGuiKey_Enter,false)))click(Setup::Primary);
            if(button(p,Setup::Close,cx-bw/2,cy+r+160*k+tm.y,bw,42*k,say("Close"),Is::Button,true))click(Setup::Close);}
    }else{
        float y=38*k+rise;p.text(f.bold,28,x,y,Text,p.fit(f.bold,28,s.title,cw));y+=44*k;{const auto tm=p.measure(f.text,16,s.text,cw);p.text(f.text,16,x,y,toneOf(s.tone,Soft),s.text,0,cw);y+=tm.y+18*k;}
        const float foot=h-92*k,options=132*k,room=foot-options-y-44*k;const float row=68*k;
        ImGui::SetCursorScreenPos({x-8*k,y});
        if(ImGui::BeginChild("##games",{cw+16*k,std::max(row,std::min(room,float(s.games.size())*(row+10*k)+4*k))},ImGuiChildFlags_NavFlattened,ImGuiWindowFlags_NoBackground)){const Pen q{ImGui::GetWindowDrawList(),f,k,p.t,dt,false};
            for(size_t n=0;n<s.games.size();++n){const auto& g=s.games[n];const auto at=ImGui::GetCursorScreenPos();const float bx=at.x+8*k,by=at.y+2*k;const auto i=hit(q,"g",int(n),bx,by,cw,row);const bool sel=int(n)==s.selected;const float on=q.ease("g"+g.folder,sel?1.f:0.f,14),gl=std::min(1.f,i.glow);
                q.box(bx,by,cw,row,mix(mix(rgb(0x111921),rgb(0x17222C),gl),rgb(0x14323C),on),14);q.edge(bx,by,cw,row,mix(mix(Hair,fade(Ice,.5f),gl),Ice,on),14,(1+on*.6f)*k);
                q.box(bx+14*k,by+(row-40*k)/2,40*k,40*k,rgb(0x8BE0FF,.13f),11);q.icon(g.usable?0xE7FC:0xE7BA,bx+34*k,by+row/2,20,g.usable?Ice:Gold);
                const float tw=q.measure(f.bold,13,g.state).x+20*k;q.box(bx+cw-tw-14*k,by+(row-25*k)/2,tw,25*k,g.usable?rgb(0x8CE99A,.14f):rgb(0xFFCF5C,.14f),12);q.text(f.bold,13,bx+cw-14*k-tw/2,by+(row-25*k)/2+3.5f*k,g.usable?Good:Gold,g.state,.5f);
                q.text(f.bold,17,bx+68*k,by+12*k,Text,g.store);q.text(f.text,14,bx+68*k,by+36*k,Soft,q.fit(f.text,14,g.folder,cw-tw-104*k));ring(q,i,bx,by,cw,row,14);if(i.clicked&&!sel){Act a;a.what=Act::Choose;a.index=int(n);act(a);}
                ImGui::SetCursorScreenPos({at.x,at.y+row+10*k});}
            ImGui::Dummy({1,1});}
        ImGui::EndChild();y+=std::max(row,std::min(room,float(s.games.size())*(row+10*k)+4*k))+(s.games.empty()?-row:0)+2*k;
        {const float bw=p.measure(f.text,Body,say("Choose another folder...")).x+34*k;if(button(p,Setup::Browse,x,y,bw,36*k,say("Choose another folder..."),Is::Button,!busy))click(Setup::Browse);if(button(p,Setup::Again,x+bw+10*k,y,std::max(120*k,p.measure(f.text,Body,say("Look again")).x+34*k),36*k,say("Look again"),Is::Button,!busy))click(Setup::Again);}
        float oy=foot-options+4*k;const std::pair<int,std::pair<const char*,bool>> all[]={{Setup::Shortcut,{"Put OpenStrand on my desktop",s.shortcut}},{Setup::Invites,{"Open invite links from friends with OpenStrand",s.invites}},{Setup::Firewall,{"Let friends join the games I host  (Windows asks you once)",s.firewall}}};
        for(auto& o:all){Node n;n.id=o.first;n.is=Is::Check;n.text=o.second.first;if(const auto t=n.text.find("  (");t!=std::string::npos)n.text.erase(t);n.text=say(n.text);n.checked=o.second.second;n.enabled=!s.games.empty();const float before=acts.size();check(p,n,x,oy,cw,28*k);(void)before;
            if(o.first==Setup::Firewall)p.text(f.text,13.5f,x+55*k+p.measure(f.text,Body,n.text).x+12*k,oy+5*k,Faint,say("Windows asks you once"));oy+=36*k;}
        p.d->AddLine({x,foot+2*k},{x+cw,foot+2*k},Hair,k);const float by=foot+20*k,bw=std::max(210*k,p.measure(f.bold,17.5f,s.primary).x+70*k);
        if(button(p,Setup::Primary,x+cw-bw,by,bw,50*k,s.primary,Is::Primary,s.ready)||(s.ready&&!s.box.on&&!navSeen()&&ImGui::IsKeyPressed(ImGuiKey_Enter,false)))click(Setup::Primary);
        if(s.removable){if(button(p,Setup::Remove,x,by+5*k,std::max(190*k,p.measure(f.text,Body,say("Remove OpenStrand")).x+34*k),40*k,say("Remove OpenStrand"),Is::Danger,true))click(Setup::Remove);}
        else p.text(f.text,14,x,by+7*k,Faint,say("Setup adds one file to the game folder. Your own saves are not touched."),0,cw-bw-24*k);}
    ImGui::End();if(s.box.on)question(p,s.box,w,h);return acts;}
}
