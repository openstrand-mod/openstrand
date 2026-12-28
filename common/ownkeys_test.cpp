// The player's own keys (ownkeys.h): an exchange whatever is chosen, there and back as text, and their names in finished texts of any language.
#define TEST_LABEL "ownkeys"
#include "ownkeys.h"
#include "test_support.h"
#include <set>
using namespace common::ownkeys;
namespace {
size_t key(const std::string& id){for(size_t i=0;i<Count;++i)if(id==Keys[i].id)return i;return Count;}
bool whole(const Board& b){std::set<unsigned> s(b.begin(),b.end());return s.size()==256;}
}
int main(){
    for(auto& k:Keys)CHECK(!name(k.usual).empty()&&byName(name(k.usual))==k.usual);
    {std::set<std::string> ids;std::set<unsigned> vks;for(auto& k:Keys){ids.insert(k.id);vks.insert(k.usual);}CHECK(ids.size()==Count&&vks.size()==Count);}
    // ---- an exchange
    auto b=usual();CHECK(format(b).empty());
    choose(b,key("ping"),'L');CHECK(of(b,key("ping"))=='L'&&of(b,key("like"))=='B'&&whole(b)&&format(b)=="ping=L,like=B");
    choose(b,key("ping"),'G');CHECK(of(b,key("ping"))=='G'&&of(b,key("like"))=='B'&&whole(b)&&codeOf(b,'G')=='B'&&codeOf(b,'L')=='G');
    choose(b,key("like"),'L');CHECK(of(b,key("like"))=='L'&&format(b)=="ping=G"&&codeOf(b,'B')=='G');
    choose(b,key("ping"),'B');CHECK(b==usual());                     // back as it was: no leftovers
    choose(b,key("ping"),0x10);CHECK(b==usual());                    // Shift is not offered
    unsigned seed=7;auto dice=[&](unsigned n){seed=seed*1103515245+12345;return seed/65536%n;};
    for(int i=0;i<4000;++i){const size_t k=dice(Count);const unsigned vk=choices()[dice(unsigned(choices().size()))].vk;choose(b,k,vk);
        if(of(b,k)!=vk||!whole(b)||parse(format(b))!=b){CHECK(!"every choice holds, meets nobody and comes back from its text");break;}}
    CHECK(parse("ping=L,nobody=G,like=Shift,,x")==parse("ping=L")&&parse("ping=G,like=G")==parse("ping=G"));
    // ---- the game's own keys are told
    CHECK(gameUse('E')==Game::Key&&gameUse('1')==Game::Key&&gameUse(0x77)==Game::List&&gameUse(0x7b)==Game::Picture);
    for(unsigned vk:{0u,unsigned('B'),unsigned('H'),unsigned('6'),0x73u,0x2du,0xc1u})CHECK(gameUse(vk)==Game::Nothing);
    // ---- in texts
    b=parse("alone=M,group=F8,quick_chat=G,players=U,hand_over=F10,rescue=Insert");
    auto en=[&](const char* s){return words(b,s,s);};
    CHECK(en("Hold F10 for 3 s to skip alone.")=="Hold M for 3 s to skip alone."&&en("F10")=="F10"&&en("\x01""F10")=="M"&&en("F1 and F100")=="F1 and F100");
    CHECK(en("Bob is carrying you. Press H to get down.")=="Bob is carrying you. Press F10 to get down.");   // each once: F10 is not turned into M afterwards
    CHECK(en("Ann X is here")=="Ann X is here"&&en("Ctrl X")=="Ctrl X"&&en("X held")=="X held"&&en("N is the default.")=="N is the default."&&en("F4 is the default.")=="F4 is the default.");
    CHECK(en("X  Quick chat")=="G  Quick chat"&&en("X (hold)  Quick chat")=="G (hold)  Quick chat"&&en("Player list: hold O")=="Player list: hold U"&&en("Tap F4, or press both sticks")=="Tap F8, or press both sticks");
    CHECK(words(b,"Hold O to see who is on the server","Segure O para ver quem est\xc3\xa1 no servidor. O anfitri\xc3\xa3o")=="Segure U para ver quem est\xc3\xa1 no servidor. O anfitri\xc3\xa3o");
    CHECK(words(b,"Hold X for eight ready lines.","X\xe3\x82\x92\xe9\x95\xb7\xe6\x8a\xbc\xe3\x81\x97")=="G\xe3\x82\x92\xe9\x95\xb7\xe6\x8a\xbc\xe3\x81\x97");
    CHECK(words(b,"Ann sent it","Ann X")=="Ann X"&&words(b,"Hold X","X\xc3\xa9nia, X")=="X\xc3\xa9nia, G");
    // ---- in use
    CHECK(words(b,"\x01X","\x01X")=="G"&&words(b,"\x01""Enter","\x01""Enter")=="Enter"&&words(b,"X","X")=="X"&&cap('X',"X")=="X");
    CHECK(!changed()&&physical('X')=='X'&&words("Hold X","Hold X")=="Hold X");
    use(b);CHECK(changed()&&physical('X')=='G'&&physical(0x1b)==0x1b&&physical(0x79)=='M'&&words("Hold X","Hold X")=="Hold G");
    use(usual());CHECK(!changed());
    // Six and H have changed places: a count stays a count, a key named by its code is the key.
    {const Board b=parse("hand_over=6");CHECK(words(b,"Story cargo only (6 put aside, kept safe)","Nur Story-Fracht (6 beiseitegelegt)")=="Nur Story-Fracht (6 beiseitegelegt)");
     CHECK(words(b,"Hold 6 s","6 s halten")=="6 s halten"&&words(b,"Press H again","Nochmal H")=="Nochmal 6"&&words(b,"6  Job board","6  Auftragstafel")=="H  Auftragstafel"&&words(b,"Press 6 again","Nochmal 6")=="Nochmal H");}
    if(failures)return 1;
    std::puts("ownkeys: ok");return 0;
}
