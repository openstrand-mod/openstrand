#pragma once
// Keys by where they are and not by their letter: the hand that rests on W A S D rests on Z Q S D of a French keyboard, and the two keys
// that turn a thing lie beside each other on a German one too. Named by the letter the player sees on them. Pure but for here().
#include <array>
#include <cstring>
#include <functional>
#include <string>
namespace mod::keyplace {
// The places that count, as an American keyboard names them, with their scan codes. Keys that stand for a word (C copy, H help) stay letters.
struct Place { char us;unsigned scan; };
constexpr std::array<Place,12> Places{{{'Q',0x10},{'W',0x11},{'E',0x12},{'R',0x13},{'T',0x14},{'A',0x1e},{'S',0x1f},{'D',0x20},{'F',0x21},{'G',0x22},{'Z',0x2c},{'X',0x2d}}};
class Board {
public:
    Board()=default;
    // vkOf: the virtual key at a scan code; charOf: what is written on a virtual key that is no letter. 0: not known.
    Board(const std::function<unsigned(unsigned)>& vkOf,const std::function<unsigned(unsigned)>& charOf){
        for(size_t i=0;i<Places.size();++i){const unsigned vk=vkOf(Places[i].scan);if(!vk||vk>0xff)continue;
            const unsigned c=vk>='A'&&vk<='Z'?vk:charOf(vk);if(c<=' '||c>0x7e)continue;   // nothing to call it by: the letter stays
            keys_[i]={vk,char(c)};}}
    unsigned at(char us) const {const auto i=find(us);return i<Places.size()&&keys_[i].vk?keys_[i].vk:unsigned(us);}
    char name(char us) const {const auto i=find(us);return i<Places.size()&&keys_[i].vk?keys_[i].name:us;}
    // "W A S D", "Z  X": two such places or more, named as they are here. Anything else as it is.
    std::string words(const std::string& s) const {
        std::string out=s;size_t n=0;
        for(size_t i=0;i<s.size();++i){if(s[i]==' ')continue;
            if(find(s[i])==Places.size()||(i+1<s.size()&&s[i+1]!=' '))return s;
            out[i]=name(s[i]);++n;}
        return n>1?out:s;}
private:
    struct Key { unsigned vk=0;char name=0; };std::array<Key,Places.size()> keys_{};
    static size_t find(char us){size_t i=0;while(i<Places.size()&&Places[i].us!=us)++i;return i;}
};
Board here();   // the keyboard of the window in front (keyplace.cpp)
}
