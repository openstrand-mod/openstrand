#include "roster.h"
#include "../common/hash.h"
#include "fast_timers.h"
#include "../core/core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::roster {
const char16_t* stateText(State s){
    switch(s){
    case State::Fine:return u"";
    case State::Loading:return u"loading";
    case State::PrivateRoom:return u"in private room";
    case State::Down:return u"down";
    case State::Caught:return u"caught by BTs";
    case State::Riding:return u"riding";
    }
    return u"";
}
namespace {
State stateOf(const Near& n){
#ifndef MUTANT_ROSTER_LOADING
    if(!n.connected||n.stale)return State::Loading;
#endif
#ifndef MUTANT_ROSTER_STATE_ORDER
    if(n.flags&ds::PrivateRoom)return State::PrivateRoom;
    if(n.flags&ds::Down)return State::Down;
#else
    if(n.flags&ds::Down)return State::Down;
    if(n.flags&ds::PrivateRoom)return State::PrivateRoom;
#endif
    if(n.flags&ds::Caught)return State::Caught;
    if(n.flags&ds::Vehicle)return State::Riding;
    return State::Fine;
}
// Group: 0 nearby with a place, 1 nearby without, 2 distant in this area (or not known), 3 distant in another area, 4 distant without a place.
int group(const Row& r){
    if(r.nearby)return r.placeKnown?0:1;
    if(!r.placeKnown)return 4;
    return r.otherArea?3:2;
}
}
bool farAway(const std::vector<Row>& rows,const std::string& name,double metres){
    bool any=false;
    for(const auto& r:rows){
        if(r.name!=name)continue;
        any=true;
#ifdef MUTANT_ROSTER_FAR_AREA
        if(r.metres<=metres)return false;
#else
        if(!r.otherArea&&r.metres<=metres)return false;   // a place not known is 0 m
#endif
    }
    return any;
}
std::vector<Row> rows(const std::vector<Near>& nearby,const std::vector<Far>& distant,const Here& here,uint64_t self,size_t* left){
    std::vector<Row> out;std::set<uint64_t> nearIcons,nearIds;
    for(auto& n:nearby){
#ifndef MUTANT_ROSTER_SELF
        if(n.id==self)continue;
#endif
        if(!nearIds.insert(n.id).second)continue;
        nearIcons.insert(n.icon);
        Row r;r.key=n.id;r.name=n.name;r.nearby=true;r.state=stateOf(n);
        r.at={n.at[0],n.at[2],n.at[1]};
        // A place is known for a player whose presence arrives and who is not in his private room (where the porter's
        // place says nothing about where he is in the world).
        r.placeKnown=here.known&&std::isfinite(n.at[0])&&std::isfinite(n.at[1])&&std::isfinite(n.at[2])&&r.state!=State::Loading&&r.state!=State::PrivateRoom;
        if(r.placeKnown){r.east=n.at[0]-here.at[0];r.north=n.at[2]-here.at[2];const double up=n.at[1]-here.at[1];
            r.metres=std::sqrt(r.east*r.east+r.north*r.north+up*up);}
        out.push_back(std::move(r));
    }
    for(auto& f:distant){
#ifndef MUTANT_ROSTER_TWICE
        if(nearIcons.count(f.id))continue;
#endif
        Row r;r.key=f.id;r.name=f.name;r.at=f.at;
        const bool finite=std::isfinite(f.at[0])&&std::isfinite(f.at[1])&&std::isfinite(f.at[2]);
#ifndef MUTANT_ROSTER_AREA
        r.otherArea=f.area&&here.area&&f.area!=here.area;
#endif
        r.placeKnown=here.known&&finite;
        if(r.placeKnown&&!r.otherArea){r.east=f.at[0]-here.at[0];r.north=f.at[1]-here.at[2];const double up=f.at[2]-here.at[1];
            r.metres=std::sqrt(r.east*r.east+r.north*r.north+up*up);}
        out.push_back(std::move(r));
    }
    std::stable_sort(out.begin(),out.end(),[](const Row& a,const Row& b){
#ifndef MUTANT_ROSTER_ORDER
        if(group(a)!=group(b))return group(a)<group(b);
#endif
        if(a.metres!=b.metres)return a.metres<b.metres;
        if(a.name!=b.name)return a.name<b.name;
        return a.key<b.key;});
    size_t cut=0;
#ifndef MUTANT_ROSTER_LIMIT
    if(out.size()>MaxRows){cut=out.size()-MaxRows;out.resize(MaxRows);}
#endif
    if(left)*left=cut;
    return out;
}
const char16_t* direction(double east,double north,bool shortForm){
    if(std::sqrt(east*east+north*north)<HereMetres)return u"";
    static const char16_t* const longNames[8]={u"north",u"north-east",u"east",u"south-east",u"south",u"south-west",u"west",u"north-west"};
    static const char16_t* const shortNames[8]={u"N",u"NE",u"E",u"SE",u"S",u"SW",u"W",u"NW"};
#ifndef MUTANT_ROSTER_DIRECTION
    double a=std::atan2(east,north);   // 0 north, clockwise
#else
    double a=std::atan2(north,east);
#endif
    int i=int(std::lround(a/(3.14159265358979323846/4)));i=((i%8)+8)%8;
    return shortForm?shortNames[i]:longNames[i];
}
std::u16string distance(double metres){
    char t[32];
    if(metres<1000)std::snprintf(t,sizeof t,"%ld m",std::lround(metres));
    else std::snprintf(t,sizeof t,"%.1f km",metres/1000);
    return wide(t);
}
std::u16string wide(const std::string& s){
    std::u16string out;
    for(size_t i=0;i<s.size();){
        const auto c=uint8_t(s[i]);uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}else if((c&0xe0)==0xc0){cp=c&0x1f;n=2;}else if((c&0xf0)==0xe0){cp=c&0x0f;n=3;}else if((c&0xf8)==0xf0){cp=c&0x07;n=4;}
        else{++i;continue;}
        if(i+n>s.size()){break;}
        bool ok=true;for(size_t k=1;k<n;++k){const auto d=uint8_t(s[i+k]);if((d&0xc0)!=0x80){ok=false;break;}cp=(cp<<6)|(d&0x3f);}
        if(!ok){++i;continue;}
        i+=n;
        if(cp<0x20||(cp>=0x7f&&cp<0xa0)||(cp>=0xd800&&cp<0xe000)||cp>0x10ffff)continue;
        if((n==2&&cp<0x80)||(n==3&&cp<0x800)||(n==4&&cp<0x10000))continue;   // overlong
        if(cp>=0x10000){cp-=0x10000;out.push_back(char16_t(0xd800+(cp>>10)));out.push_back(char16_t(0xdc00+(cp&0x3ff)));}
        else out.push_back(char16_t(cp));
    }
    return out;
}
namespace {
std::u16string nameOf(const Row& r){
    auto n=wide(r.name);
    if(n.empty())n=u"Player "+wide(std::to_string(r.key&0xffffff));
    if(n.size()>NameChars){size_t cut=NameChars;if(n[cut-1]>=0xd800&&n[cut-1]<0xdc00)--cut;n=n.substr(0,cut)+u"..";}
    return n;
}
std::u16string where(const Row& r,bool shortForm){
    if(r.otherArea)return u"another region";
    if(!r.placeKnown)return r.nearby?u"":u"place not known";
    const auto* d=direction(r.east,r.north,shortForm);
    if(!*d)return r.metres<HereMetres?u"here":distance(r.metres);   // straight above or below
    return distance(r.metres)+u" "+d;
}
}
std::u16string rowText(const Row& r,bool watched){
    std::u16string t=watched?u"> ":u"   ";
    t+=nameOf(r);
    auto w=where(r,true);if(!w.empty())t+=u"  "+w;
    if(r.state!=State::Fine){t+=u"  ";t+=stateText(r.state);}
    return t;
}
std::u16string watchText(const Row& r){
    auto w=where(r,false);
    return u"Watching "+nameOf(r)+u": "+(w==u"another region"?u"in another region":w);
}
std::u16string title(size_t players,int pingMs){
    auto t=u"Players: "+wide(std::to_string(players));
    if(pingMs>=0)t+=u" · ping "+wide(std::to_string(pingMs))+u" ms";
    return t;
}
std::u16string body(const std::vector<Row>& rs,size_t left,uint64_t watching,size_t page){
    std::u16string b;
    if(rs.empty())b=u"Nobody else on this server now.";
    const size_t pages=std::max<size_t>(1,(rs.size()+PageRows-1)/PageRows);
    const size_t start=std::min(page,pages-1)*PageRows;
#ifndef MUTANT_ROSTER_PAGE_LIMIT
    const size_t end=std::min(rs.size(),start+PageRows);
#else
    const size_t end=rs.size();
#endif
    for(size_t i=start;i<end;++i){auto& r=rs[i];if(!b.empty())b+=u"\n";b+=rowText(r,watching&&r.key==watching);}
    if(pages>1)b+=u"\nPgUp/PgDn  page "+wide(std::to_string(start/PageRows+1))+u"/"+wide(std::to_string(pages));
    if(left)b+=u"\n   and "+wide(std::to_string(left))+u" more";
    if(watching)for(auto& r:rs)if(r.key==watching){b+=u"\n\n"+watchText(r);break;}
    b+=watching?u"\n[ ]  watch another   Esc  stop watching":u"\n[ ]  watch a player";
    return b;
}
uint64_t pick(const std::vector<Row>& rs,uint64_t current,bool forward){
    std::vector<uint64_t> can;
    for(auto& r:rs){
#ifndef MUTANT_ROSTER_PICK_PLACE
        if(!r.placeKnown||r.otherArea)continue;
#endif
        can.push_back(r.key);}
    if(can.empty())return 0;
    auto it=std::find(can.begin(),can.end(),current);
    if(it==can.end())return forward?can.front():can.back();
    size_t i=size_t(it-can.begin());
    return forward?can[(i+1)%can.size()]:can[(i+can.size()-1)%can.size()];
}
WatchView watchView(bool spectateOn,bool cameraGaveUp){
#ifndef MUTANT_ROSTER_VIEW
    return spectateOn&&!cameraGaveUp?WatchView::Camera:WatchView::Marker;
#else
    return spectateOn?WatchView::Camera:WatchView::Marker;
#endif
}
uint64_t markId(uint64_t key){
    uint64_t h=common::Fnv64ShortBasis;
    auto mix=[&](uint64_t v,unsigned n){unsigned char b[8];for(unsigned i=0;i<n;++i)b[i]=uint8_t(v>>(8*i));h=common::fnv1a64Bytes(b,n,h);};
    mix(key,8);
    mix(0x57,1);   // 'W': nine bytes, never a ping's twelve
    return 0x5047000000000000ull|(h&0xffffffffffffull);
}
void List::stopWatching(const char* why){
    if(!watching_)return;
    ++counters_.stops;log_(std::string("ROSTER watch off: ")+why+"\n");watching_=0;watched_.reset();
}
void List::close(){
    stopWatching("closed");
    page_=0;keyed_=false;
    if(!shown_)return;
    api_.hide();shown_=false;log_("ROSTER hidden\n");
}
void List::tick(const Keys& k,bool allowed,const std::vector<Row>& rs,size_t left,int pingMs,uint64_t now){
#ifndef MUTANT_ROSTER_EVENT
    const bool want=k.held&&allowed;
#else
    const bool want=k.held;
#endif
    if(!want){
        page_=0;keyed_=false;
#ifndef MUTANT_ROSTER_RELEASE
        stopWatching(k.held?"a game event or menu":"released");
#endif
#ifndef MUTANT_ROSTER_HIDE
        if(shown_){api_.hide();shown_=false;log_("ROSTER hidden\n");}
#endif
        return;
    }
#ifndef MUTANT_ROSTER_ESC
    if(k.stop&&watching_){stopWatching("Esc");keyed_=true;}
#endif
    if(k.next||k.prev){
        const uint64_t was=watching_,next=pick(rs,watching_,k.next);
        if(next&&next!=was){watching_=next;++counters_.picks;keyed_=true;
            for(size_t i=0;i<rs.size();++i)if(rs[i].key==next){
#ifndef MUTANT_ROSTER_PICK_PAGE
                page_=i/PageRows;
#endif
                std::string n;for(auto ch:nameOf(rs[i]))n+=ch>=0x20&&ch<0x7f?char(ch):'?';log_("ROSTER watching "+std::to_string(next)+" ("+n+")\n");}}
        else if(!next)log_("ROSTER nobody to watch: no player with a place in this region\n");
    }
    watched_.reset();
    if(watching_){
        for(auto& r:rs)if(r.key==watching_)watched_=r;
#ifndef MUTANT_ROSTER_GONE
        if(!watched_)stopWatching("the player is gone");
        else if(!watched_->placeKnown||watched_->otherArea)stopWatching("their place is not known here");
#endif
    }
    const size_t pages=std::max<size_t>(1,(rs.size()+PageRows-1)/PageRows);
    page_=std::min(page_,pages-1);
#ifndef MUTANT_ROSTER_PAGE_KEYS
    if(k.pageDown||k.pageUp){page_=(page_+(k.pageDown?1:pages-1))%pages;keyed_=true;}
#endif
    auto t=title(rs.size()+left,pingMs);auto b=body(rs,left,watching_,page_);
    const bool changed=t!=title_||b!=body_;
    if(shown_&&!changed)return;
#ifndef MUTANT_ROSTER_REFRESH
    // A key's change shows within RefreshMs; distances and the ping alone at most every SettleMs (each draw is the
    // caption shown anew).
    const auto& tm=mod::activeTimers();
    if(shown_&&now<drawnAt_+(keyed_?tm.rosterRefreshMs:tm.rosterSettleMs))return;
#endif
    if(!shown_&&now<retryAt_)return;
    // Drawn again: the common telop is shown anew (its earlier text hidden first, so two never stand together).
    if(shown_)api_.hide();
    if(api_.show(t,b)){
        if(!shown_){++counters_.opens;log_("ROSTER shown: "+std::to_string(rs.size()+left)+" players\n");}
        shown_=true;keyed_=false;drawnAt_=now;title_=t;body_=b;++counters_.draws;}
    else{if(shown_)log_("ROSTER hidden: the HUD refused the new list\n");shown_=false;retryAt_=now+RetryMs;}
}
}
