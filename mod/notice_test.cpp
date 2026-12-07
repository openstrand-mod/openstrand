#include "notice.h"
#include <cstdio>
#include <vector>
using namespace mod::notice;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"notice oracle: %s\n",#x);++failures;}}while(0)
struct Hud {std::vector<std::u16string> shown;std::vector<uint8_t> icons;bool there=true;std::vector<std::string> log;
    Api api(){Api a;a.show=[this](const std::u16string& t,uint8_t icon){if(!there)return false;shown.push_back(t);icons.push_back(icon);return true;};return a;}
    Notifier make(){return Notifier(api(),[this](const std::string& r){log.push_back(r);});}};
int main(){
    CHECK(text(Kind::Down,"Higgs")==u"Higgs is down.");CHECK(text(Kind::Up,"")==u"Your partner is back on his feet.");
    CHECK(text(Kind::Caught,"<b>Sam{0}  ")==u"bSam0 has been caught by BTs.");   // markup characters never reach the UI
    CHECK(text(Kind::Free,"Higgs")==u"Higgs got free."&&text(Kind::Call,"Higgs")==u"Higgs is calling out.");
    CHECK(text(Kind::Chat,"Higgs").empty()&&text(Kind::Story,"Higgs").empty());   // finished lines carry their own text
    {   // Events by name: told in order, spaced out, and waiting through loading until the world is there.
        Hud h;auto n=h.make();uint64_t t=0;
        n.event(Kind::Down,"Fragile",t);n.event(Kind::Up,"Fragile",t);n.event(Kind::Call,"Fragile",t);
        for(int i=0;i<50;++i)n.tick(t+=100,false);
        CHECK(h.shown.empty()&&n.pending()==3);
        n.tick(t+=100,true);CHECK(h.shown.size()==1&&h.shown[0]==u"Fragile is down.");
        n.tick(t+=100,true);CHECK(h.shown.size()==1);                                           // the gap
        uint64_t first=t-100;while(h.shown.size()<2&&t<first+10000)n.tick(t+=100,true);
        CHECK(h.shown.size()==2&&h.shown[1]==u"Fragile is back on his feet."&&t-first>=Notifier::GapMs);
        while(h.shown.size()<3&&t<first+20000)n.tick(t+=100,true);
        CHECK(h.shown.size()==3&&h.shown[2]==u"Fragile is calling out."&&n.pending()==0);
        CHECK(h.log.size()==3&&h.log[0]=="NOTICE shown: down\n"&&h.log[2]=="NOTICE shown: call\n");
    }
    {   // A like: one line with the like icon, by name; other lines keep the plain icon.
        Hud h;auto n=h.make();uint64_t t=0;
        n.event(Kind::Caught,"Higgs",t);n.tick(t+=100,true);CHECK(h.shown.size()==1&&h.icons[0]==PlainIcon);
        for(int i=0;i<40;++i)n.tick(t+=100,true);
        n.event(Kind::Liked,"Higgs",t);n.tick(t+=100,true);
        CHECK(h.shown.size()==2&&h.shown[1]==u"Higgs sent you a like."&&h.icons[1]==LikeIcon);
        CHECK(h.log.back()=="NOTICE shown: liked\n");
    }
    {   // The HUD is not there: tried again, then dropped; a flapping link never grows the queue.
        Hud h;h.there=false;auto n=h.make();uint64_t t=0;
        n.event(Kind::Down,"A",t);n.tick(t,true);
        for(;t<Notifier::GiveUpMs-100;t+=100)n.tick(t,true);
        CHECK(n.pending()==1&&h.log.empty());
        n.tick(Notifier::GiveUpMs,true);CHECK(n.pending()==0&&h.log.size()==1&&h.log[0].find("dropped")!=std::string::npos);
        for(int i=0;i<40;++i){n.event(Kind::Down,"A",t);n.tick(t+=100,true);}
        CHECK(n.pending()<=Notifier::MaxPending);
        h.there=true;h.log.clear();unsigned before=n.shown();for(int i=0;i<400;++i)n.tick(t+=100,true);
        CHECK(n.shown()-before<=Notifier::MaxPending+1&&n.pending()==0);
    }
    {   // Lines about this player's builds on the server (strand_notices.h) arrive finished, wait for the world, and
        // keep the gap and the bound.
        Hud h;auto n=h.make();uint64_t t=0;
        for(;t<120000;t+=100)n.tick(t,true);
        CHECK(h.shown.empty());                                                                                // nothing queued: nothing said
        n.strand(u"Your ladder is not shared on North: only members' builds are shared here.",t);
        for(int i=0;i<10;++i)n.tick(t+=100,false);
        CHECK(h.shown.empty()&&n.pending()==1);                                                                // a cutscene: it waits
        n.tick(t+=100,true);
        CHECK(h.shown.size()==1&&h.shown[0]==u"Your ladder is not shared on North: only members' builds are shared here."&&h.icons[0]==PlainIcon&&h.log.back()=="NOTICE shown: strand\n");
        for(int i=0;i<6;++i)n.strand(u"line "+std::u16string(1,char16_t(u'0'+i)),t);
        CHECK(n.pending()==Notifier::MaxPending);
        n.tick(t+=100,true);CHECK(h.shown.size()==1);                                                 // 2.5 s apart
        for(uint64_t end=t+20000;t<end;)n.tick(t+=100,true);
        CHECK(h.shown.size()==5&&h.shown[1]==u"line 2"&&h.shown[4]==u"line 5");                               // the newest four
    }
    {   // Group play's pings (grouppings.h): finished lines, the chat's short gap, the plain icon.
        Hud h;auto n=h.make();uint64_t t=1000;n.tick(t,true);
        n.ping(u"Ann pinged a place here.",t);n.ping(u"Bob pinged a place 40 m away.",t);
        n.tick(t+=100,true);CHECK(h.shown.size()==1&&h.shown[0]==u"Ann pinged a place here."&&h.icons[0]==PlainIcon&&h.log.back()=="NOTICE shown: ping\n");
        n.tick(t+=Notifier::ChatGapMs,true);CHECK(h.shown.size()==2&&h.shown[1]==u"Bob pinged a place 40 m away.");
    }
    {   // More than four distinct story decisions survive ordinary traffic and a long cutscene/loading screen.
        Hud h;auto n=h.make();uint64_t t=1000;
        std::vector<std::u16string> expected;
        for(int i=0;i<20;++i){
            auto line=u"Story decision "+std::u16string(1,char16_t(u'A'+i));expected.push_back(line);
            n.story(line,t);n.chat(u"ordinary chat",t);n.tick(t+=100,false);
        }
        CHECK(n.pending()==20+Notifier::MaxPending&&h.shown.empty());
        n.tick(t+=10*Notifier::GiveUpMs,false);CHECK(h.shown.empty()&&n.pending()==24);
        for(int i=0;i<20;++i)n.tick(t+=Notifier::GapMs,true);
        CHECK(h.shown==expected&&n.pending()==Notifier::MaxPending);
        n.tick(t+=Notifier::ChatGapMs,true);CHECK(h.shown.size()==21&&h.shown.back()==u"ordinary chat");
    }
    {   // Consecutive identical waiting stories merge, including across ordinary traffic; A/B/A stays three entries.
        Hud h;auto n=h.make();uint64_t t=1000;
        n.story(u"Everyone is here: hand in now.",t);n.chat(u"chat",t);
        for(int i=0;i<999;++i)n.story(u"Everyone is here: hand in now.",t);
        CHECK(n.pending()==2);
        n.story(u"Other decision",t);n.story(u"Everyone is here: hand in now.",t);
        CHECK(n.pending()==4);
        n.tick(t,true);
        CHECK(h.shown.size()==1&&h.shown[0]==u"Everyone is here: hand in now. (x1000)"&&h.icons[0]==PlainIcon);
        CHECK(h.log.back()=="NOTICE shown: story\n");
        n.tick(t+=Notifier::GapMs-1,true);CHECK(h.shown.size()==1);
        n.tick(++t,true);CHECK(h.shown.size()==2&&h.shown.back()==u"Other decision");
        n.tick(t+=Notifier::GapMs,true);CHECK(h.shown.size()==3&&h.shown.back()==u"Everyone is here: hand in now.");
    }
    {   // HUD refusal never expires a story, and ordinary lines cannot pass it while it waits to retry.
        Hud h;h.there=false;auto n=h.make();uint64_t t=1000;
        n.chat(u"chat",t);n.story(u"Agreed: finish early.",t);n.story(u"Return the case.",t);
        n.tick(t,true);n.tick(t+=10*Notifier::GiveUpMs,true);
        CHECK(n.pending()==3&&h.log.empty());h.there=true;
        n.tick(++t,true);CHECK(h.shown.empty());   // still inside RetryMs
        n.tick(t+=Notifier::RetryMs,true);
        CHECK(h.shown.size()==1&&h.shown[0]==u"Agreed: finish early.");
        n.tick(t+=Notifier::GapMs,true);CHECK(h.shown.size()==2&&h.shown[1]==u"Return the case.");
        n.tick(t+=Notifier::ChatGapMs,true);CHECK(h.shown.size()==3&&h.shown[2]==u"chat");
    }
    {   // Long decisions and a repeat suffix crossing the native 160-unit limit still reach the HUD in full.
        Hud h;auto api=h.api();auto show=api.show;
        api.show=[show](const std::u16string& line,uint8_t icon){return line.size()<=160&&show(line,icon);};
        Notifier n(api,[&](const std::string& row){h.log.push_back(row);});uint64_t t=1000;
        const std::u16string line=std::u16string(159,u'A')+u"\U0001f44d"+std::u16string(40,u'B');
        n.story(line,t);n.story(line,t);n.story(u"Next",t);
        n.tick(t,true);CHECK(h.shown.size()==1&&h.shown[0]==std::u16string(159,u'A')&&n.pending()==2);
        n.tick(t+=Notifier::GapMs,true);
        CHECK(h.shown.size()==2&&h.shown[0]+h.shown[1]==line+u" (x2)"&&n.pending()==1);
        n.tick(t+=Notifier::GapMs,true);CHECK(h.shown.size()==3&&h.shown.back()==u"Next"&&n.pending()==0);
    }
    if(!failures)std::puts("notice checks passed");
    return failures?1:0;
}
