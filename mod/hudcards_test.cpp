// The story's rows as cards of the overlay (hudcards.h): what storypanel.cpp and storycards.cpp write, with its colours and marks.
#include "hudcards.h"
#include "hudtext.h"
#define TEST_LABEL "hudcards"
#include "../common/test_support.h"
using namespace mod::hudcards;using Is=mod::overlay::Bit::Is;using mod::hudtext::Line;
namespace {
std::u16string row(const std::function<void(Line&)>& f){Line l(120);f(l);return l.str();}
void words(){
    auto b=bits(row([](Line& l){l.text("Go to the destination: ").colour("yellow","1 of 2 there").text(", waiting for Bea");}));
    CHECK(b.size()==3&&b[0].text=="Go to the destination: "&&b[0].is==Is::Text&&b[1].text=="1 of 2 there"&&b[1].is==Is::Call&&b[2].is==Is::Text);
    b=bits(row([](Line& l){l.text("Everyone is here: hand in at the terminal ").glyph("actc_Decide");}));CHECK(b.size()==1&&b[0].text=="Everyone is here: hand in at the terminal");
    b=bits(row([](Line& l){l.text("a < b");}));CHECK(b.size()==1&&b[0].text=="a < b");CHECK(bits(u"").empty());
    b=bits(row([](Line& l){l.text("Confirm ").glyph("actc_Decide").text(" asks Bea . 60 s");}));CHECK(b.size()==1&&b[0].text=="Confirm: asks Bea \xC2\xB7 60 s");}
void marks(){
    const auto b=bits(u"[Y][B][g][+][x][s][ ]   You 1, Bea 1");CHECK(b.size()==8);if(b.size()!=8)return;
    const Is want[]={Is::Mine,Is::Friend,Is::Ground,Is::Delivered,Is::Lost,Is::Stored,Is::Open,Is::Text};for(size_t i=0;i<8;++i)CHECK(b[i].is==want[i]);
    CHECK(b[1].text=="B"&&b[0].text.empty()&&b[7].text=="   You 1, Bea 1");
    CHECK(bits(u"See [Order No. 4] there").size()==1);}                                              // no mark
void card(){
    auto n=note({u"[Order No. 27] Smart Drug: 3 cases",u"[Y]   You 1",u""});CHECK(n.on&&n.rows.size()==2&&n.rows[0].size()==2&&n.rows[0][0].is==Is::Number&&n.rows[0][0].text=="Order No. 27"&&n.rows[0][1].text==" Smart Drug: 3 cases");
    const auto h=note({u"HAND-IN: [Order No. 2] Name"});CHECK(h.rows[0].size()==3&&h.rows[0][0].text=="HAND-IN: ");
    CHECK(!note({}).on&&key(n)!=key(h)&&key(n)==key(note({u"[Order No. 27] Smart Drug: 3 cases",u"[Y]   You 1"})));}
}
int main(){words();marks();card();if(failures)return 1;std::puts("hudcards test ok");}
