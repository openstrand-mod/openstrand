#include "talkview.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;using namespace mod::talkview;
int main(){
    {   // Written as it is spoken: slower where a sentence ends, and all of it at a press.
        Talk t({"Yes. You made it.","Will you go?"},{"I will","Not today"},1000);CHECK(t.line()==0&&t.shown(1000)==0&&t.speaks(1000)&&!t.asks(1000));
        size_t was=0;for(uint64_t ms=0;ms<4000;ms+=16){const size_t n=t.shown(1000+ms);CHECK(n>=was&&n-was<=1);was=n;}CHECK(was==17&&t.whole(5000));
        uint64_t dot=0,next=0;for(uint64_t ms=0;ms<2000;++ms){if(!dot&&t.shown(1000+ms)==4)dot=ms;if(!next&&t.shown(1000+ms)==5)next=ms;}CHECK(next-dot>=PauseMs);
        Talk q({"Yes. You made it.","Will you go?"},{"I will","Not today"},1000);CHECK(!q.press(Key::On,1050).over&&q.shown(1060)<4);            // too soon after it began
        CHECK(!q.press(Key::On,1300).over&&q.whole(1300)&&q.line()==0);CHECK(!q.press(Key::On,1400).over&&q.line()==1&&q.shown(1400)==0);
        CHECK(!q.press(Key::Down,1500).over&&q.chosen()==0);CHECK(!q.press(Key::Second,1500).over);                                               // nothing is asked yet
        CHECK(!q.press(Key::On,1600).over&&q.asks(1600));q.press(Key::Down,1800);CHECK(q.chosen()==1);q.press(Key::Down,1810);CHECK(q.chosen()==0);q.press(Key::Up,1820);CHECK(q.chosen()==1);
        const auto e=q.press(Key::On,1900);CHECK(e.over&&e.heard&&e.answer==2);}
    {   Talk t({"Go?"},{"Yes","No"},0);CHECK(t.whole(1000));CHECK(!t.press(Key::Third,1000).over);const auto e=t.press(Key::First,1000);CHECK(e.over&&e.heard&&e.answer==1);
        Talk u({"Go?"},{"Yes"},0);const auto b=u.press(Key::Back,10);CHECK(b.over&&!b.heard&&b.answer==0);
        Talk n({"That is all I know."},{},0);CHECK(!n.asks(5000));const auto g=n.press(Key::On,5000);CHECK(g.over&&g.heard&&g.answer==0);
        Talk none({},{},0);CHECK(none.text().empty()&&none.whole(1)&&!none.press(Key::On,500).over);}
    {   // Letters, not bytes; and those of Japanese take longer.
        Talk j({"\xe3\x81\x82\xe3\x81\x84\xe3\x81\x86\xe3\x81\x88"},{},0);CHECK(j.shown(100000)==4&&j.shown(120)==2);Talk r({"\xd0\x94\xd0\xb0"},{},0);CHECK(r.shown(100000)==2&&r.whole(60));}
    // ---- The camera: it sees the face, he is not between, and it looks from beside him.
    const auto open=[](const Vec3&,const Vec3&){return true;};
    for(double far:{.4,.9,1.4,2.,2.6})for(double turn=0;turn<6.28;turn+=.7){
        const Vec3 face{100,50,11.6},his{100+far*std::sin(turn),50+far*std::cos(turn),11.6};const auto v=shot(face,his,1.6,open);CHECK(v);if(!v)continue;
        const double d=std::hypot(v->at[0]-face[0],v->at[1]-face[1]);CHECK(d>CloseMetres-.01&&d<Metres+.01);
        const auto f=flycam::forward(*v);Vec3 to{face[0]-v->at[0],face[1]-v->at[1],face[2]-v->at[2]};const double n=std::sqrt(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]);CHECK((f[0]*to[0]+f[1]*to[1]+f[2]*to[2])/n>.98);
        // His head to the line between: half a metre, unless he is behind the camera.
        const double hx=his[0]-face[0],hy=his[1]-face[1],ux=(v->at[0]-face[0])/d,uy=(v->at[1]-face[1])/d,along=hx*ux+hy*uy,side=std::fabs(hx*uy-hy*ux);CHECK(along>d+.4||side>=.49||(far<.55&&side>far*.84));
        CHECK(hx*ux+hy*uy>=0);}
    {   // Somebody who lies there is looked down at; one who stands is not.
        const auto low=shot({0,0,.2},{0,2,1.6},.2,open),tall=shot({0,0,1.62},{0,2,1.6},1.62,open);CHECK(low&&tall&&low->at[2]>.5&&low->pitch>.15&&tall->at[2]<1.75&&std::fabs(tall->pitch)<.1);}
    {   // A wall on one side: the other one. No room at all: none.
        const auto wall=[](const Vec3&,const Vec3& to){return to[0]>-.2;};const auto v=shot({0,0,1.6},{0,2,1.6},1.6,wall);CHECK(v&&v->at[0]>-.2);
        const auto near=[](const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1])<1.7;};const auto w=shot({0,0,1.6},{0,2,1.6},1.6,near);CHECK(w&&std::hypot(w->at[0],w->at[1])<1.7);
        CHECK(!shot({0,0,1.6},{0,2,1.6},1.6,[](const Vec3&,const Vec3&){return false;}));}
    // Somebody who sits behind a ledge all around: over it, so that more than the eyes is seen; under a ceiling from closer by, and as well as it can be where neither helps.
    {   double ceiling=9,ledge=.7;const auto rock=[&](const Vec3& a,const Vec3& b){const double d=std::hypot(b[0],b[1]),u=d>.7?.7/d:1;return (d<=.7||a[2]+(b[2]-a[2])*u>ledge)&&b[2]<ceiling;};
        const Vec3 face{0,0,.75},his{0,2,1.62},chest{0,0,.45};const auto apart=[](const flycam::View& v){return std::hypot(v.at[0],v.at[1]);};
        const auto flat=shot(face,his,.75,open),over=shot(face,his,.75,rock);CHECK(flat&&over&&flat->at[2]<1.1&&over->at[2]>1.2&&over->pitch>flat->pitch&&!rock(chest,flat->at)&&rock(chest,over->at)&&apart(*over)>2);
        ceiling=1.1;const auto low=shot(face,his,.75,rock);CHECK(low&&low->at[2]<1.1&&rock(chest,low->at)&&apart(*low)<1.3);
        ledge=.74;ceiling=1;const auto eyes=shot(face,his,.75,rock);CHECK(eyes&&!rock(chest,eyes->at)&&rock(face,eyes->at));}
    // Somebody who sits and cannot turn round: their face is seen, whichever side he comes from, and never through him.
    for(double sits:{0.,1.,2.5,4.})for(double from=0;from<6.28;from+=.3){const Vec3 face{5,6,.8},his{5+1.6*std::sin(from),6+1.6*std::cos(from),1.6};const auto v=shot(face,his,.8,open,sits);CHECK(v);if(!v)continue;
        const double cx=v->at[0]-face[0],cy=v->at[1]-face[1],n=std::hypot(cx,cy);CHECK((cx*std::sin(sits)+cy*std::cos(sits))/n>-.2);
        const double hx=his[0]-face[0],hy=his[1]-face[1],along=(hx*cx+hy*cy)/n;CHECK(along<=0||along>n+.4||std::fabs(hx*cy-hy*cx)/n>=.49);}
    {   const auto v=*shot({0,0,1.6},{0,2,1.6},1.6,open);const auto d=drift(v,{0,0,1.6},20000);const double a=std::hypot(v.at[0],v.at[1]),b=std::hypot(d.at[0],d.at[1]);CHECK(b<a&&b>a*.9);
        const auto l=lens(70,0,2),m=lens(70,1,2);CHECK(l.across==70&&l.softFar==0&&std::fabs(m.across-Across)<1e-4&&m.softFar==1&&m.nearSharp<2&&m.farSharp>2&&m.farFuzzy>m.farSharp);}
    if(failures)return 1;
    std::puts("PASS: lines written as they are spoken, answers, and a camera beside him with a clear view of the face");return 0;}
