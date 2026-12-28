#pragma once
// Chinese, Japanese and Korean for the fonts of the overlay and of the launcher (Dear ImGui): Windows' own fonts for them, merged into the ones
// in use. Read once, when the first line needs them: they are 13 to 20 MB each. Both weights share a file when there is no bold one.
#include "../vendor/imgui/imgui.h"
#include "../common/tongue.h"
#include "widelines.h"
#include <cfloat>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
namespace mod::widefonts {
inline std::vector<char>* file(const std::string& path){
    static std::map<std::string,std::vector<char>> read;auto i=read.find(path);if(i!=read.end())return i->second.empty()?nullptr:&i->second;
    auto& v=read[path];FILE* f=std::fopen(path.c_str(),"rb");if(!f)return nullptr;
    std::fseek(f,0,SEEK_END);const long n=std::ftell(f);std::fseek(f,0,SEEK_SET);
    if(n>0&&n<64*1024*1024){v.resize(size_t(n));if(std::fread(v.data(),1,v.size(),f)!=v.size())v.clear();}
    std::fclose(f);return v.empty()?nullptr:&v;}
// Into both fonts what `need` (tongue::Han, Kana, Hangul) asks for and `have` does not have yet; `code`: the language in use, whose shapes come first.
inline void add(ImFont* text,ImFont* bold,const std::string& folder,unsigned need,unsigned& have,const std::string& code){
    namespace t=common::tongue;need&=~have;if(!need||!text)return;
    // A font is sized by the height of its line, and Yu Gothic's is 1.10 of a letter where that of the others is 1.32 to 1.33: at the same size its letters were a fifth larger.
    constexpr float Usual=20,YuGothic=Usual*1.102f/1.33f;
    auto merge=[&](const char* plain,const char* heavy,float size){
        for(ImFont* to:{text,bold}){if(!to||(to==bold&&bold==text))continue;
            auto* data=to==bold?file(folder+heavy):nullptr;if(!data)data=file(folder+plain);
            if(!data)continue;
            ImFontConfig c;c.MergeMode=true;c.DstFont=to;c.FontDataOwnedByAtlas=false;ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data->data(),int(data->size()),size,&c);}};
    // Chinese characters have the shapes of the language in use; what its font does not have (simplified ones in the Japanese font) the other one has.
    if(code=="ja"&&need&(t::Kana|t::Han))merge("YuGothM.ttc","YuGothB.ttc",YuGothic);
    if(need&t::Han)merge("msyh.ttc","msyhbd.ttc",Usual);
    if(code!="ja"&&need&t::Kana)merge("YuGothM.ttc","YuGothB.ttc",YuGothic);
    if(need&t::Hangul){merge("malgun.ttf","malgunbd.ttf",Usual);have|=t::Hangul;}
    have|=need;}
// The text with its line ends set where Chinese, Japanese and Korean want them (widelines.h); null: the drawing library breaks it well by itself.
inline const std::string* lines(ImFont* font,float px,float wrap,const std::string& s){
    if(wrap<=0||s.size()<4||!widelines::needed(s))return nullptr;
    static std::map<std::string,std::string> kept;const std::string key=std::to_string(size_t(font))+" "+std::to_string(int(px*8))+" "+std::to_string(int(wrap))+" "+s;
    if(auto i=kept.find(key);i!=kept.end())return &i->second;
    if(kept.size()>600)kept.clear();
    std::map<char32_t,double> wide;
    return &(kept[key]=widelines::broken(s,wrap,[&](char32_t c){auto i=wide.find(c);if(i==wide.end()){std::string one;unicode::append(one,c);i=wide.emplace(c,font->CalcTextSizeA(px,FLT_MAX,0,one.c_str(),one.c_str()+one.size()).x).first;}return i->second;}));}
}
