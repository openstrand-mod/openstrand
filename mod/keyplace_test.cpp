// Keys by their place (keyplace.h) on an American, a French, a German, a Russian and a Dvorak keyboard.
#include "../common/test_support.h"
#include "keyplace.h"
#include <map>
using namespace mod::keyplace;
static Board board(const std::map<char,unsigned>& other,const std::map<unsigned,unsigned>& chars={}){
    return Board([=](unsigned scan)->unsigned{for(auto& p:Places)if(p.scan==scan){auto i=other.find(p.us);return i==other.end()?unsigned(p.us):i->second;}return 0;},[=](unsigned vk){auto i=chars.find(vk);return i==chars.end()?0u:i->second;});}
int main(){
    const Board none,us=board({}),fr=board({{'W','Z'},{'A','Q'},{'Q','A'},{'Z','W'}}),de=board({{'Z','Y'}}),dv=board({{'W',0xbc},{'S','O'},{'D','E'},{'E',0xbe},{'Q',0xde},{'Z',0xba},{'X','Q'}},{{0xbc,','},{0xbe,'.'},{0xba,';'}});
    for(auto* b:{&none,&us}){CHECK(b->at('W')=='W'&&b->words("W A S D")=="W A S D"&&b->at('H')=='H');}
    CHECK(fr.at('W')=='Z'&&fr.at('A')=='Q'&&fr.at('S')=='S'&&fr.words("W A S D")=="Z Q S D"&&fr.words("E  Q")=="E  A"&&fr.words("Z  X")=="W  X");
    CHECK(de.at('Z')=='Y'&&de.words("Z  X")=="Y  X"&&de.words("W A S D")=="W A S D");
    CHECK(dv.at('W')==0xbc&&dv.words("W A S D")==", A O E"&&dv.at('Q')=='Q');        // nothing to call that key by: its letter
    // Only places: a key that stands for a word, a chord and a single letter stay.
    for(const char* s:{"C","E","Ctrl Y","Enter","A-Z","PgDn PgUp","+  -","1 - 9","","W A Shift"})CHECK(fr.words(s)==s);
    if(failures)return 1;
    std::puts("key places: ok");return 0;}
