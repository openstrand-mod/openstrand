// Carrying another player in group play (carryplayer.h), without a game: whom the key asks, the two games' Links
// talking through a lossless wire and through a lossy one, every way a carry ends, the place at the back, the lines.
#include "carryplayer.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace mod::carryplayer;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"carryplayer oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static bool has(const Step& s,Line::Kind k){for(auto& l:s.lines)if(l.kind==k)return true;return false;}
// Two games: A (id 1) carries, B (id 2) is down. deliver() moves every due send from one Link to the other.
struct Pair {
    Link a,b;uint64_t now=1000;bool bDown=true,bFree=true,aFree=true;std::vector<Step> atA,atB;std::vector<Send> wire;
    void deliver(bool lose=false){
        for(int round=0;round<8;++round){bool any=false;
            for(int side=0;side<2;++side){Link& from=side?b:a;Link& to=side?a:b;const uint64_t id=side?2:1;
                while(auto s=from.next(now)){from.sent();any=true;wire.push_back(*s);
                    if(lose)continue;
                    auto step=to.receive(now,s->msg,id,s->serial,side?false:bDown,side?aFree:bFree);(side?atA:atB).push_back(step);}}
            if(!any)break;}
    }
    void tick(bool aSees=true,bool bSees=true,bool event=false){atA.push_back(a.tick(now,aSees,event));atB.push_back(b.tick(now,bSees,false));}
    bool told(const std::vector<Step>& v,Line::Kind k){for(auto& s:v)if(has(s,k))return true;return false;}
    bool released(){for(auto& s:atB)if(s.release)return true;return false;}
    bool held(){for(auto& s:atB)if(s.hold)return true;return false;}
    size_t sends(Msg m){size_t n=0;for(auto& s:wire)if(s.msg==m)++n;return n;}
};
int main(){
    {   // The kinds and the End's serial.
        CHECK(isCarryKind(73)&&isCarryKind(76)&&!isCarryKind(72)&&!isCarryKind(77)&&!isCarryKind(1)&&!isCarryKind(61));
        auto e=parseEnd(endSerial(Why::SetDown,0x123456));CHECK(e&&e->why==Why::SetDown&&e->carry==0x123456);
        CHECK(!parseEnd(0x00123456)&&!parseEnd(0x09123456)&&!parseEnd(endSerial(Why::Lost,0)));
        CHECK(carrySerial(0xff000007)==7);
    }
    {   // Whom the key asks: the nearest shown player within 3 m who is down or caught.
        std::array<double,3> here{0,0,0};
        std::vector<Candidate> all{{5,{1,0,0},true,0},{6,{2.5,0,0},true,ds::Down},{7,{1.5,0,0},true,ds::Caught},{8,{0.5,0,0},false,ds::Down},{9,{4,0,0},true,ds::Down}};
        CHECK(target(here,all)==std::optional<uint64_t>(7));                 // not 5 (up), not 8 (hidden), not 9 (4 m)
        all.erase(all.begin()+2);CHECK(target(here,all)==std::optional<uint64_t>(6));
        CHECK(!target(here,{{5,{1,0,0},true,0},{9,{4,0,0},true,ds::Down}}));
        CHECK(needsCarry(ds::Down)&&needsCarry(ds::Caught)&&!needsCarry(0));
    }
    {   // The place at the back: behind the carrier along his forward row and up along his up row, his rotation.
        mod::puppet::Transform t;t.position={10,20,30};t.rotation={1,0,0, 0,1,0, 0,0,1};
        auto p=backPlace(t);CHECK(std::fabs(p.position[0]-10)<1e-9&&std::fabs(p.position[1]-(20-BackBehind))<1e-9&&std::fabs(p.position[2]-(30+BackUp))<1e-9&&p.rotation==t.rotation);
        t.rotation={0,-1,0, 1,0,0, 0,0,1};   // facing +x
        p=backPlace(t);CHECK(std::fabs(p.position[0]-(10-BackBehind))<1e-9&&std::fabs(p.position[1]-20)<1e-9);
        // The State axes (y up) from position and yaw, as double.h fromState turns them: yaw 0 faces +z there.
        auto s=backState({10,30,20},0);CHECK(std::fabs(s[0]-10)<1e-9&&std::fabs(s[1]-(30+BackUp))<1e-9&&std::fabs(s[2]-(20-BackBehind))<1e-9);
        s=backState({10,30,20},std::acos(-1)/2);CHECK(std::fabs(s[0]-(10-BackBehind))<1e-9&&std::fabs(s[2]-20)<1e-9);
    }
    {   // The whole carry on a lossless wire: ask, accept (B held), holds, A sets B down (B let go), each End twice.
        Pair p;
        auto s=p.a.press(p.now,2,true,0x01000007);CHECK(p.a.role()==Role::Asking&&p.a.serial()==7&&s.lines.empty());
        p.deliver();
        CHECK(p.a.role()==Role::Carrying&&p.b.role()==Role::Carried&&p.b.other()==1&&p.held()&&!p.released());
        CHECK(p.told(p.atA,Line::Carrying)&&p.told(p.atB,Line::Carried));
        CHECK(p.a.counts().carried==1&&p.b.counts().beenCarried==1);
        // Holds every 8 s keep B carried past 20 s.
        for(int i=0;i<30;++i){p.now+=1000;p.tick();p.deliver();}
        CHECK(p.b.role()==Role::Carried&&p.sends(Msg::Hold)>=3);
        s=p.a.press(p.now,std::nullopt,true,99);CHECK(has(s,Line::SetDown)&&p.a.role()==Role::None);
        p.deliver();CHECK(p.b.role()==Role::None&&p.released()&&p.told(p.atB,Line::SetYouDown));
        p.now+=EndAgainMs;p.deliver();CHECK(p.sends(Msg::End)==2);   // the second End, harmless at B
        CHECK(p.b.role()==Role::None);
    }
    {   // B gets down by himself: A is told.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        auto s=p.b.press(p.now,std::nullopt,true,77);CHECK(has(s,Line::GotDown)&&s.release&&p.b.role()==Role::None);
        p.deliver();CHECK(p.a.role()==Role::None&&p.told(p.atA,Line::TheyGotDown));
    }
    {   // B is not down: refused, A told so; B not held.
        Pair p;p.bDown=false;p.a.press(p.now,2,true,5);p.deliver();
        CHECK(p.a.role()==Role::None&&p.b.role()==Role::None&&!p.held()&&p.a.counts().refused==1);
        bool notDown=false;for(auto& st:p.atA)for(auto& l:st.lines)if(l.kind==Line::Refused&&l.why==Why::NotDown)notDown=true;CHECK(notDown);
    }
    {   // B cannot be held (riding along, a game event): refused as busy.
        Pair p;p.bFree=false;p.a.press(p.now,2,true,5);p.deliver();CHECK(p.a.role()==Role::None&&!p.held()&&p.told(p.atA,Line::Refused));
    }
    {   // B is carried by A; C (id 3) asks too: refused, B stays with A.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        auto s=p.b.receive(p.now,Msg::Ask,3,9,true,true);CHECK(!s.hold&&p.b.role()==Role::Carried&&p.b.other()==1);
        auto o=p.b.next(p.now);CHECK(o&&o->msg==Msg::End&&o->to==3&&parseEnd(o->serial)&&parseEnd(o->serial)->why==Why::Busy);
    }
    {   // A repeated ask is answered once.
        Link b;auto s=b.receive(1000,Msg::Ask,1,5,true,true);CHECK(s.hold);b.next(1000);b.sent();
        s=b.receive(1100,Msg::Ask,1,5,true,true);CHECK(!s.hold&&!b.next(1100));
    }
    {   // No answer: the ask is over after 5 s; the key does not ask twice meanwhile.
        Pair p;p.a.press(p.now,2,true,5);p.deliver(true);
        auto s=p.a.press(p.now+1000,2,true,6);CHECK(p.a.role()==Role::Asking&&p.a.serial()==5);
        p.now+=AnswerWaitMs;p.tick();CHECK(p.a.role()==Role::None&&p.told(p.atA,Line::NoAnswer));
    }
    {   // An accept from someone else, or for another serial, or late, carries nobody and tells its sender to get down.
        Link a;a.press(1000,2,true,5);a.next(1000);a.sent();
        a.receive(1100,Msg::Accept,3,5,false,true);CHECK(a.role()==Role::Asking);
        auto o=a.next(1100);CHECK(o&&o->msg==Msg::End&&o->to==3);a.sent();
        a.receive(1200,Msg::Accept,2,6,false,true);CHECK(a.role()==Role::Asking);a.next(1200);a.sent();
        a.tick(1000+AnswerWaitMs,true,false);CHECK(a.role()==Role::None);
        a.receive(1000+AnswerWaitMs+100,Msg::Accept,2,5,false,true);CHECK(a.role()==Role::None);
        o=a.next(1000+AnswerWaitMs+100);CHECK(o&&o->msg==Msg::End&&o->to==2&&parseEnd(o->serial)->carry==5);
    }
    {   // An End for another carry, or from another player, changes nothing.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        p.b.receive(p.now,Msg::End,1,endSerial(Why::SetDown,6),false,true);CHECK(p.b.role()==Role::Carried);
        p.b.receive(p.now,Msg::End,3,endSerial(Why::SetDown,5),false,true);CHECK(p.b.role()==Role::Carried);
        p.a.receive(p.now,Msg::End,2,endSerial(Why::GotDown,4),false,true);CHECK(p.a.role()==Role::Carrying);
    }
    {   // The carrier's holds stop (his game crashed, his End lost): B gets down by himself after 20 s, not before.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        uint64_t start=p.now;Step s;
        while(p.now<start+HoldLostMs-1000){p.now+=500;s=p.b.tick(p.now,true,false);CHECK(!s.release);}
        p.now=start+HoldLostMs;s=p.b.tick(p.now,true,false);CHECK(s.release&&has(s,Line::LostCarrier)&&p.b.role()==Role::None);
    }
    {   // Every End lost: A still carries; his next Hold reaches B, who is free, and B answers End: A stops.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        p.b.press(p.now,std::nullopt,true,1);p.deliver(true);p.now+=EndAgainMs;p.deliver(true);
        CHECK(p.a.role()==Role::Carrying&&p.b.role()==Role::None);
        for(int i=0;i<10&&p.a.role()==Role::Carrying;++i){p.now+=1000;p.tick();p.deliver();}
        CHECK(p.a.role()==Role::None&&p.told(p.atA,Line::LostThem));
    }
    {   // The other not shown for 3 s ends it on both sides; shown again in time it does not.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        p.now+=1000;p.tick(false,true);p.now+=1000;p.tick(true,true);p.now+=2500;p.tick(false,true);CHECK(p.a.role()==Role::Carrying);
        p.now+=GoneMs;p.tick(false,true);CHECK(p.a.role()==Role::None&&p.told(p.atA,Line::LostThem));
        Pair q;q.a.press(q.now,2,true,5);q.deliver();
        q.now+=500;q.tick(true,false);q.now+=GoneMs;auto s=q.b.tick(q.now,false,false);CHECK(s.release&&q.b.role()==Role::None);
    }
    {   // A game event at the carrier's: he sets B down.
        Pair p;p.a.press(p.now,2,true,5);p.deliver();
        p.now+=100;auto s=p.a.tick(p.now,true,true);CHECK(p.a.role()==Role::None&&has(s,Line::SetDown));
        p.deliver();CHECK(p.b.role()==Role::None&&p.released());
        Link b;b.receive(1000,Msg::Ask,1,5,true,true);s=b.tick(1100,true,true);CHECK(s.release&&b.role()==Role::None);
    }
    {   // The key refused: not free, nobody near.
        Link a;auto s=a.press(1000,2,false,5);CHECK(has(s,Line::NotNow)&&a.role()==Role::None&&!a.next(1000));
        s=a.press(1000,std::nullopt,true,5);CHECK(has(s,Line::Nobody)&&a.role()==Role::None&&!a.next(1000));
    }
    {   // The outbox: a send the rate holds back waits, the earliest first, and goes after OutboxMs.
        Link a;a.press(1000,2,true,5);auto o=a.next(1000);CHECK(o&&o->msg==Msg::Ask);   // not sent
        CHECK(a.next(1000+OutboxMs-1)&&!a.next(1000+OutboxMs)&&a.counts().dropped==1);
        Link b;b.receive(1000,Msg::Ask,1,5,true,true);b.press(1000,std::nullopt,true,1);   // Accept, End, End (later)
        o=b.next(1000);CHECK(o&&o->msg==Msg::Accept);b.sent();o=b.next(1000);CHECK(o&&o->msg==Msg::End);b.sent();
        CHECK(!b.next(1000)&&b.next(1000+EndAgainMs));
    }
    {   // H shared with the hand-over: one owner per press. Carrying while a carry goes on or a player near is down or
        // caught; the hand-over otherwise; each alone takes every press it is given.
        CHECK(keyOwner(true,true,Role::None,true)==KeyOwner::Carry);          // a down player near: carried, not handed cargo
        CHECK(keyOwner(true,true,Role::None,false)==KeyOwner::Handover);      // nobody down near: the hand-over's
        for(auto r:{Role::Asking,Role::Carrying,Role::Carried})CHECK(keyOwner(true,true,r,false)==KeyOwner::Carry);   // H again ends it
        CHECK(keyOwner(false,true,Role::None,true)==KeyOwner::Handover&&keyOwner(true,false,Role::None,false)==KeyOwner::Carry);
        CHECK(keyOwner(false,false,Role::None,true)==KeyOwner::None&&std::string(keyOwnerName(KeyOwner::Handover))=="hand-over");
    }
    {   // The lines.
        CHECK(line({Line::Carrying,2},"Ann")==u"You are carrying Ann."&&line({Line::Carried,1},"Bob")==u"Bob is carrying you. Press H to get down.");
        CHECK(line({Line::SetDown,2},"")==u"You set a player down."&&line({Line::SetYouDown,1},"Bob")==u"Bob set you down.");
        CHECK(line({Line::Refused,2,Why::NotDown},"Ann")==u"Ann is not down."&&line({Line::Refused,2,Why::Busy},"Ann")==u"Ann cannot be carried now.");
        CHECK(line({Line::Nobody},"")==u"Nobody near you is down or caught."&&line({Line::LostCarrier,1},"Bob")==u"Bob is no longer carrying you.");
    }
    if(failures)return 1;
    std::puts("carryplayer: whom the key asks, both games' links on a lossless and a lossy wire, every end, the back place, the lines");
    return 0;
}
