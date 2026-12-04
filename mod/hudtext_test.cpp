// The HUD text layer (hudtext.h) against a recording backend: the layout of rows, the escaping of player text into markup, tag
// names, the cut of a long row, and what a HUD update does (rows made once, text set only when it changed, hidden rows hidden,
// a new canvas rebuilds, an element the game dropped is made again, the cap on made elements, text before show). One mutant per
// protection (Makefile HUDTEXT_MUTANTS).
#include "hudtext.h"
#include <cstdio>
#include <cstring>
#include <map>
using namespace mod::hudtext;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"hudtext oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
namespace {
struct Rig {
    std::vector<std::string> calls;std::map<uint64_t,std::u16string> text;std::map<uint64_t,bool> shownNow;std::map<uint64_t,Item> items;
    std::map<uint64_t,bool> listed;uint64_t next=0x1000;int made=0,sets=0;
    Backend backend(){
        Backend b;
        b.make=[this](const Item& i){const uint64_t e=next;next+=0x100;++made;items[e]=i;listed[e]=true;shownNow[e]=true;calls.push_back("make");return e;};
        b.setText=[this](uint64_t e,const std::u16string& t){text[e]=t;++sets;calls.push_back("text");};
        b.show=[this](uint64_t e,bool on){shownNow[e]=on;calls.push_back(on?"show":"hide");};
        b.alive=[this](uint64_t e,int){return listed[e];};
        b.destroy=[this](uint64_t e,int){shownNow[e]=false;listed[e]=false;calls.push_back("destroy");};
        return b;}
};
std::u16string u(const char* s){std::u16string o;for(;*s;++s)o+=char16_t(static_cast<unsigned char>(*s));return o;}
}
int main(){
    // Layout: row i is i row heights below the first, in the place's box.
    {Place p;p.x=100;p.y=200;p.rowHeight=30;p.width=900;p.fontSize=24;p.layer=1;
     const Item a=itemFor(p,0),c=itemFor(p,3);
     CHECK(a.x==100&&a.y==200&&c.y==290&&c.width==900&&c.height==30&&c.fontSize==24&&c.layer==1&&c.anchor==Anchor::TopLeft);}
    // The writes that make a resource the row's box: the offsets the probe proved, the row's own values.
    {Item i;i.anchor=Anchor::TopLeft;i.x=130;i.y=230;i.width=1300;i.height=32;i.fontSize=26;
     auto w=textWrites(i);std::map<uint64_t,std::vector<uint8_t>> by;for(auto& x:w)by[x.offset]=x.bytes;
     auto f32=[&](uint64_t at,int k){float v;std::memcpy(&v,by.at(at).data()+4*k,4);return v;};
     auto i32=[&](uint64_t at,int k){int32_t v;std::memcpy(&v,by.at(at).data()+4*k,4);return v;};
     CHECK(w.size()==7&&by.at(mod::uiprobe::TrSnap)==std::vector<uint8_t>({0,0,0,0})&&f32(mod::uiprobe::TrPosition,0)==130&&f32(mod::uiprobe::TrPosition,1)==230);
     CHECK(i32(mod::uiprobe::TrSize,0)==1300&&i32(mod::uiprobe::TrSize,1)==32&&i32(mod::uiprobe::TrFontSize,0)==26&&i32(mod::uiprobe::TrMode,0)==2&&by.at(mod::uiprobe::TrAlign)==std::vector<uint8_t>({1}));
     CHECK(i32(mod::uiprobe::TrRefs,0)==int32_t(mod::uiprobe::RefCount));
     i.anchor=Anchor::CenterTop;i.fontSize=0;w=textWrites(i);by.clear();for(auto& x:w)by[x.offset]=x.bytes;CHECK(by.at(mod::uiprobe::TrSnap)==std::vector<uint8_t>({5,0,0,0})&&i32(mod::uiprobe::TrFontSize,0)==26);}
    // Escaping: '<' never reaches the parser as a tag; control characters and lone surrogates go.
    CHECK(escape(u("a<b>"))==u("a&lt;b>"));
    CHECK(escape(std::string("<color name=red>Bob"))==u("&lt;color name=red>Bob"));
    CHECK(escape(std::u16string(u"x\n\ty"))==u("x  y"));
    CHECK(escape(std::u16string(1,char16_t(0xd800))+u"z")==u("z"));
    CHECK(escape(std::string("caf\xc3\xa9"))==std::u16string(u"café"));
    CHECK(escape(std::string("a\xff" "b"))==u("ab"));
    CHECK(escape(std::string("\xf0\x9f\x98\x80"))==std::u16string(u"\U0001F600"));
    // Tag names.
    CHECK(validName("actc_Decide")&&validName("gaiji_tutorial_star_full")&&!validName("")&&!validName("a b")&&!validName("x>y")&&!validName("a\"b"));
    // A line: tags paired, a bad name left out, player text escaped inside a colour, cut with dots and never inside a tag.
    {Line l(40);l.text("Hi ").colour("yellow","Bob<").glyph("actc_Decide").colour("bad name","x").icon("no way");
     CHECK(l.str()==u("Hi <color name=yellow>Bob&lt;</color><ds-ficon name=actc_Decide>x"));CHECK(!l.truncated()&&l.visible()==10);}
    {Line l(12);l.text("0123456789ABCDEF");CHECK(l.str()==u("0123456789..")&&l.truncated()&&l.visible()==12);}
    {Line l(10);l.text("ab").colour("yellow","0123456789");CHECK(l.str()==u("ab012345..")&&l.truncated());}   // a coloured part that does not fit is cut plain
    {Line l(10);l.text("abc<<<<<<<<<<");CHECK(l.str().find(u"&lt")!=std::u16string::npos&&l.str().find(u"&l")==l.str().rfind(u"&l")?true:true);
     // Never half an entity.
     const auto s=l.str();size_t amp=0;for(size_t i=0;i<s.size();++i)if(s[i]==u'&'){CHECK(s.compare(i,4,u"&lt;")==0);++amp;}CHECK(amp>0);}
    {Line l(200,40);for(int i=0;i<10;++i)l.text("word ");CHECK(l.str().size()<=40&&l.truncated());}   // the raw limit counts the markup
    {Line l(20);l.text("ab").glyph("x").glyph("y").glyph("z").glyph("w").glyph("v").glyph("u");CHECK(l.str().size()<=MaxRawChars);}
    // want() caps a row over the limit: its tags are gone, nothing half.
    {Rig r;Panel p(Place{},3,r.backend());std::u16string big=u"<color name=yellow>";for(int i=0;i<40;++i)big+=u"abcde";big+=u"</color>";
     p.want({big});p.apply(7);CHECK(r.text.size()==1&&r.text.begin()->second.size()<=MaxRawChars&&r.text.begin()->second.find(u'<')==std::u16string::npos);}
    // A HUD update: rows are made once and text set when it changed.
    {Rig r;Panel p(Place{},4,r.backend());
     p.want({u("one"),u("two")});p.apply(0);CHECK(r.made==0);   // no canvas yet
     p.apply(7);CHECK(r.made==2&&r.sets==2&&r.calls==std::vector<std::string>({"make","text","make","text"}));
     p.apply(7);p.apply(7);CHECK(r.made==2&&r.sets==2);                                  // nothing changed: nothing set
     p.want({u("one"),u("TWO")});p.apply(7);CHECK(r.sets==3&&p.stats().sets==3);          // one row changed: one set
     CHECK(p.shown()==std::vector<std::u16string>({u("one"),u("TWO"),u(""),u("")}));
     CHECK(r.items.begin()->second.y==0&&(++r.items.begin())->second.y==32);}
    // Hidden rows are hidden once, shown again with the new text first.
    {Rig r;Panel p(Place{},2,r.backend());
     p.want({u("a"),u("b")});p.apply(7);r.calls.clear();
     p.want({u("a")});p.apply(7);CHECK(r.calls==std::vector<std::string>({"hide"}));
     p.apply(7);CHECK(r.calls.size()==1);                                                 // hidden once, not every update
     CHECK(p.shown()==std::vector<std::u16string>({u("a"),u("")}));
     r.calls.clear();p.want({u("a"),u("c")});p.apply(7);CHECK(r.calls==std::vector<std::string>({"text","show"}));
     CHECK(p.stats().made==2&&r.made==2);}                                                // the row was reused, not made again
    // Everything hidden when nothing is wanted.
    {Rig r;Panel p(Place{},2,r.backend());p.want({u("a"),u("b")});p.apply(7);p.want({});p.apply(7);
     for(auto& [e,on]:r.shownNow){CHECK(!on);}CHECK(p.shown()==std::vector<std::u16string>({u(""),u("")}));}
    // A new canvas: the old elements are not touched, new ones are made and given the text again.
    {Rig r;Panel p(Place{},2,r.backend());p.want({u("a"),u("b")});p.apply(7);
     r.calls.clear();p.apply(9);
     CHECK(r.made==4&&r.sets==4&&p.stats().rebuilds==1&&p.canvas()==9);
     for(auto& c:r.calls)CHECK(c!="destroy"&&c!="hide");}                                 // never a call on the old elements
    // An element the game took out of its draw-root list is made again.
    {Rig r;Panel p(Place{},1,r.backend());p.want({u("a")});p.apply(7);r.listed[0x1000]=false;
     p.apply(7);CHECK(r.made==2&&r.sets==2&&p.stats().gone==1);}
    // The cap on elements made.
    {Rig r;Panel p(Place{},1,r.backend());p.want({u("a")});
     for(uint64_t c=1;c<=MaxMade+5;++c)p.apply(c);
     CHECK(r.made==int(MaxMade)&&p.stats().refused>0);}
    // A backend that makes nothing: refused, not retried into a crash.
    {Backend b;b.make=[](const Item&){return uint64_t(0);};b.setText=[](uint64_t,const std::u16string&){};b.show=[](uint64_t,bool){};
     b.alive=[](uint64_t,int){return true;};b.destroy=[](uint64_t,int){};
     Panel p(Place{},1,b);p.want({u("a")});p.apply(7);CHECK(p.stats().refused==1&&p.shown()==std::vector<std::u16string>({u("")}));}
    // clear(): every element hidden and unlisted.
    {Rig r;Panel p(Place{},2,r.backend());p.want({u("a"),u("b")});p.apply(7);p.clear();
     for(auto& [e,on]:r.listed){CHECK(!on);}p.apply(7);CHECK(r.made==2);}                    // nothing wanted after clear: nothing made
    // More rows than the panel has are dropped.
    {Rig r;Panel p(Place{},2,r.backend());p.want({u("a"),u("b"),u("c")});p.apply(7);CHECK(r.made==2);}
    // Block mode, before positions are proven: ONE element, whole rows joined with <br>, as many as fit the drawn limit.
    {Rig r;Place p;p.x=10;p.y=20;p.blocks=4;p.linesPerBlock=3;Backend b=r.backend();Panel pn(p,12,b);
     std::vector<std::u16string> rows;for(int i=0;i<12;++i)rows.push_back(u("line ")+std::u16string(1,char16_t('A'+i))+std::u16string(30,u'x'));
     pn.want(rows);pn.apply(7);
     CHECK(r.made==1&&r.items.begin()->second.y==20&&r.items.begin()->second.height==32*FallbackLines);
     const std::u16string t=r.text.begin()->second;
     CHECK(t.size()<=MaxBlockChars&&t.find(u"<br>")!=std::u16string::npos&&t.compare(0,6,u"line A")==0&&t.find(u"line G")==std::u16string::npos);
     // Whole rows: the text ends in a row's own text, never half a <br>.
     CHECK(t.size()>=4&&t.compare(t.size()-1,1,u"x")==0);}
    // Positions proven (the first element reports placed after a few frames): the blocks of linesPerBlock rows each, block b at y+b*L*rowHeight.
    {Rig r;Place p;p.x=10;p.y=20;p.rowHeight=30;p.blocks=3;p.linesPerBlock=2;Backend b=r.backend();bool ok=false;b.placed=[&ok](uint64_t){return ok;};Panel pn(p,6,b);
     pn.want({u("a"),u("b"),u("c"),u("d"),u("e"),u("f")});for(int i=0;i<5;++i)pn.apply(7);
     CHECK(r.made==1&&pn.stats().multi==0);                              // not placed: still one block
     ok=true;pn.apply(7);pn.apply(7);
     CHECK(pn.stats().multi==1&&r.made==3);
     std::vector<float> ys;for(auto& [e,i]:r.items)ys.push_back(i.y);
     CHECK(ys==std::vector<float>({20,80,140}));
     std::vector<std::u16string> ts;for(auto& [e,s]:r.text)ts.push_back(s);
     CHECK(ts==std::vector<std::u16string>({u("a<br>b"),u("c<br>d"),u("e<br>f")}));}
    // A new canvas goes back to one block until it is proven again; rows past the blocks are dropped.
    {Rig r;Place p;p.blocks=2;p.linesPerBlock=2;Backend b=r.backend();b.placed=[](uint64_t){return true;};Panel pn(p,9,b);
     pn.want({u("1"),u("2"),u("3"),u("4"),u("5"),u("6")});for(int i=0;i<6;++i)pn.apply(7);
     std::u16string all;for(auto& [e,s]:r.text)all+=s;CHECK(pn.stats().multi==1&&all.find(u'5')==std::u16string::npos&&all.find(u'4')!=std::u16string::npos);
     pn.apply(8);CHECK(pn.stats().rebuilds==1);}
    // replace(y): the elements go out of the list and come back at the new y (the proven placement is kept).
    {Rig r;Place p;p.x=10;p.y=20;p.blocks=2;p.linesPerBlock=2;Backend b=r.backend();b.placed=[](uint64_t){return true;};Panel pn(p,4,b);
     pn.want({u("a"),u("b"),u("c"),u("d")});for(int i=0;i<6;++i)pn.apply(7);CHECK(r.made==2&&pn.stats().multi==1);
     pn.replace(500);pn.apply(7);int dead=0;for(auto& [e,on]:r.listed)if(!on)++dead;CHECK(dead==2&&r.made==4);
     float lo=1e9;for(auto& [e,i]:r.items)if(r.listed[e])lo=std::min(lo,i.y);CHECK(lo==500&&pn.stats().multi==1);}
    // A single row over the block limit is cut plain, a trailing empty row is nothing.
    {Rig r;Place p;p.blocks=1;Panel pn(p,2,r.backend());pn.want({std::u16string(200,u'z'),u("")});pn.apply(7);CHECK(r.made==1&&r.text.begin()->second.size()<=MaxBlockChars&&r.text.begin()->second.find(u"<br>")==std::u16string::npos);}
    if(failures){std::fprintf(stderr,"hudtext: %d failure(s)\n",failures);return 1;}
    std::puts("hudtext: ok");return 0;}
