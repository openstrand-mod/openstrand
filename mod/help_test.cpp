#include "help.h"
#include <cstdio>
#include <vector>
#include "../common/test_support.h"
using namespace mod::help;
struct Hud {
    unsigned shows=0,hides=0;bool there=true;std::u16string title,text;Place at;std::vector<std::string> log;
    Api api(){Api a;a.show=[this](const std::u16string& t,const std::u16string& b,const Place& p){if(!there)return false;++shows;title=t;text=b;at=p;return true;};
        a.hide=[this]{++hides;};return a;}
    Page page(){return Page(api(),[this](const std::string& r){log.push_back(r);});}
};
bool has(const std::u16string& text,const char16_t* part){return text.find(part)!=std::u16string::npos;}
int main(){
    CHECK(keyName('K')==u"K"&&keyName(0x70)==u"F1"&&keyName(0x78)==u"F9"&&keyName(0x71)==u"F2"&&keyName(0x10)==u"?");
    {   // Always the two keys of the mod itself; the others only when they do something in this session.
        auto t=body({});CHECK(has(t,u"F1 (hold)")&&has(t,u"F2  Mark a bug")&&!has(t,u"Ping")&&!has(t,u"Like")&&!has(t,u"Give blood")&&!has(t,u"Ride")&&!has(t,u"route")&&!has(t,u"materials")&&!has(t,u"story"));
        CHECK(!has(t,u"switches"));
        Facts f;f.ping=0x42;f.like=true;f.rescue=0x4e;f.route=0x4b;f.materials=0x55;f.story=0x78;f.debug=0x72;f.server=0x50;f.chat=0x59;f.quickChat=0x58;t=body(f);CHECK(has(t,u"\nY  Text chat")&&has(t,u"\nX (hold)  Quick chat")&&has(t,u"\nF3  Test mode switches")&&has(t,u"\nP  Server and players"));
        f.pullFree=true;CHECK(has(body(f),u"N  Help a nearby player caught by BTs struggle free"));f.pullFree=false;
        CHECK(has(t,u"\nB  Ping")&&has(t,u"\nL  Like")&&has(t,u"\nN  Give blood")&&!has(t,u"Ride")&&has(t,u"\nK  Record")&&has(t,u"\nU  Drop")&&has(t,u"\nF9  Catch up"));
        CHECK(!has(t,u"Find something")&&!has(t,u"Build your own"));f.play=0x7a;f.build=0x75;CHECK(has(body(f),u"\nF11  Find something to play\nF6  Build your own job, from the air"));
        CHECK(has(t,u"\nL  Like the nearest player")&&!has(t,u"partner"));CHECK(!has(t,u"Gestures"));f.gestures=true;CHECK(has(body(f),u"\nNumPad 1-5  Gestures"));}
    {   // Group keys are independent: show only enabled features and use the configured hand-over key.
        Facts f;auto t=body(f);
        CHECK(!has(t,u"Hand the cargo")&&!has(t,u"Give blood")&&!has(t,u"Ping")&&!has(t,u"Like"));
        f.handover='H';t=body(f);
        CHECK(has(t,u"\nH  Hand the cargo you hold to the player next to you"));
        CHECK(!has(t,u"Give blood")&&!has(t,u"Ping")&&!has(t,u"Like"));
        f.handover='G';t=body(f);
        CHECK(has(t,u"\nG  Hand the cargo")&&!has(t,u"\nH  "));
        f.handover=0;f.rescue='N';t=body(f);
        CHECK(has(t,u"\nN  Give blood to a nearby player who is down or caught by BTs"));
        CHECK(!has(t,u"Hand the cargo")&&!has(t,u"Ping")&&!has(t,u"Like"));
        f.rescue=0;f.ping='B';t=body(f);
        CHECK(has(t,u"\nB  Ping")&&!has(t,u"Like")&&!has(t,u"Hand the cargo")&&!has(t,u"Give blood"));
        f.ping=0;f.like=true;t=body(f);
        CHECK(has(t,u"\nL  Like the nearest player")&&!has(t,u"Ping")&&!has(t,u"Hand the cargo")&&!has(t,u"Give blood"));
        f.ping='B';f.handover='H';f.rescue='N';t=body(f);
        CHECK(has(t,u"\nB  Ping")&&has(t,u"\nL  Like the nearest player")&&has(t,u"\nH  Hand the cargo")&&has(t,u"\nN  Give blood"));}
    {   // H's other uses in group play (carrying a down player, loading another's vehicle) and the player list: each only when on.
        Facts f;auto t=body(f);
        CHECK(!has(t,u"Carry a nearby player")&&!has(t,u"load the cargo")&&!has(t,u"Players near you"));
        f.carry='H';t=body(f);
        CHECK(has(t,u"\nH  Carry a nearby player who is down or caught by BTs")&&!has(t,u"Hand the cargo")&&!has(t,u"load the cargo"));
        f.carry=0;f.load='H';t=body(f);
        CHECK(has(t,u"\nH  Next to another player's vehicle: load the cargo you hold onto it")&&!has(t,u"Carry a nearby player"));
        f.load=0;f.roster=true;t=body(f);
        CHECK(has(t,u"\nO (hold)  Players near you; [ and ] watch one, Esc stops")&&!has(t,u"Carry a nearby player"));
        f.handover='H';f.carry='H';f.load='H';t=body(f);
        CHECK(has(t,u"\nH  Hand the cargo")&&has(t,u"\nH  Carry a nearby player")&&has(t,u"\nH  Next to another player's vehicle")&&has(t,u"\nO (hold)"));
        f.route='K';CHECK(has(body(f),u"\nK  Record a route")&&!has(body(f),u"start it with the players near"));
        f.routeTogether=true;CHECK(has(body(f),u"\nK  Record a route; at a loaded challenge's start: start it with the players near"));}
    {   // On the card: by what they are for, only what works here, and no heading over nothing.
        const auto cap=[](unsigned k){std::string s;for(char16_t c:keyName(k))s+=char(c);return "<"+s+">";};
        auto g=groups({},cap);CHECK(g.size()==1&&g[0].title=="The mod"&&g[0].rows.size()==2&&g[0].rows[0].first=="<F1>");
        Facts f;f.group=0x73;f.status=0x74;f.handover='H';f.carry='H';f.gestures=true;g=groups(f,cap);
        CHECK(g.size()==4&&g[0].rows.size()==1&&g[0].rows[0].first=="<F4>"&&g[1].rows.size()==2&&g[1].rows[1].first=="<H>"&&g[2].rows.size()==1&&g[2].rows[0].first=="NumPad 1-5"&&g[3].rows.size()==3);
        size_t all=0;f.roster=f.like=f.pingAim=true;f.ping=f.server=f.load=f.rescue=f.ride=f.chat=f.quickChat=f.play=f.build=f.route=f.materials=f.debug='X';for(auto& x:groups(f,cap)){all+=x.rows.size();for(auto& r:x.rows)CHECK(!r.first.empty()&&r.second.size()<=46);}
        CHECK(all==21);}
    {   // Shown once for a hold, gone on release, and again for the next hold.
        Hud h;auto p=h.page();p.place={2,.5f,.25f};
        p.tick(false,true,{},0);CHECK(!h.shows&&!h.hides&&!p.shown());
        p.tick(true,true,{},10);CHECK(h.shows==1&&p.shown()&&h.title==Title&&has(h.text,u"F2")&&h.at.pivot==2&&h.at.x==.5f&&h.at.y==.25f);
        for(uint64_t t=20;t<2000;t+=50)p.tick(true,true,{},t);CHECK(h.shows==1&&!h.hides);
        p.tick(false,true,{},2000);CHECK(h.hides==1&&!p.shown());p.tick(false,true,{},2050);CHECK(h.hides==1);
        p.tick(true,true,{},2100);CHECK(h.shows==2);}
    {   // A game event or a load ends it, with the key still held; it comes back after.
        Hud h;auto p=h.page();p.tick(true,false,{},0);CHECK(!h.shows);
        p.tick(true,true,{},10);CHECK(h.shows==1);p.tick(true,false,{},20);CHECK(h.hides==1&&!p.shown());
        p.tick(true,true,{},30);CHECK(h.shows==2);}
    {   // No HUD yet: asked again only after the wait, and nothing to hide.
        Hud h;h.there=false;auto p=h.page();p.tick(true,true,{},100);CHECK(!p.shown());h.there=true;
        p.tick(true,true,{},100+RetryMs-1);CHECK(!h.shows);p.tick(true,true,{},100+RetryMs);CHECK(h.shows==1);}
    {   // close(): once.
        Hud h;auto p=h.page();p.close();CHECK(!h.hides);p.tick(true,true,{},0);p.close();p.close();CHECK(h.hides==1);}
    // Only what is a tag stays one.
    CHECK(safe(u"kind: < 3 > beach\n> yaw: < 90 >")==u"kind: &lt; 3 > beach\n> yaw: &lt; 90 >"&&safe(u"A<B")==u"A&lt;B"&&safe(u"")==u""&&safe(u"<")==u"&lt;"&&safe(u"<3")==u"&lt;3");
    CHECK(safe(u"<color name=yellow>F1</color><br>x<br/>")==u"<color name=yellow>F1</color><br>x<br/>"&&safe(u"<ds-ficon name=actc_Decide>")==u"<ds-ficon name=actc_Decide>");
    CHECK(safe(u"<bridge>")==u"&lt;bridge>"&&safe(u"<color")==u"&lt;color"&&safe(u"<color <br>")==u"&lt;color <br>");
    // Longer than the screen: on in the next line, set in; short ones, tags and what cannot be broken stay.
    {const std::u16string word=u"abcdefghi ";std::u16string many;for(int k=0;k<12;++k)many+=word;many+=u"end";
     const auto f=folded(u"F1  Short\n"+many+u"\nN  Last",140);size_t lines=1,longest=0,run=0;for(auto c:f){if(c==u'\n'){++lines;run=0;}else longest=std::max(longest,++run);}
     CHECK(lines==4&&longest<=90&&longest>70&&f.compare(0,10,u"F1  Short\n")==0&&f.find(u"\n      abcdefghi")!=std::u16string::npos&&f.substr(f.size()-8)==u"\nN  Last");
     auto back=f;for(size_t at;(at=back.find(u"\n      "))!=std::u16string::npos;)back.replace(at,7,u" ");CHECK(back==u"F1  Short\n"+many+u"\nN  Last");
     CHECK(folded(u"",140).empty()&&folded(std::u16string(300,u'x'),140)==std::u16string(300,u'x')&&folded(u"<br>"+many,140)==u"<br>"+many&&folded(many,1000)!=f);
     const auto zh=folded(std::u16string(60,u'\u4f60'),140);CHECK(zh.find(u"\n      ")==45&&zh.size()==67);}
    {auto lines=[](size_t n){std::u16string t;for(size_t k=1;k<n;++k)t+=u'\n';return t;};
     CHECK(risen(lines(5),180)==180&&risen(lines(15),180)==180&&risen(lines(18),180)<80&&risen(lines(18),180)>60&&risen(lines(40),180)==20&&risen(lines(18),30)==30);}
    if(!failures)std::puts("help page checks passed");
    return failures?1:0;
}
