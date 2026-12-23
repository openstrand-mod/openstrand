#pragma once
// Chinese, Japanese and Korean for the fonts of the overlay and of the launcher (Dear ImGui): Windows' own fonts for them, merged into the ones
// in use. Read once, when the first line needs them: they are 13 to 20 MB each. Both weights share a file when there is no bold one.
#include "../vendor/imgui/imgui.h"
#include "../common/tongue.h"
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
    auto merge=[&](const char* plain,const char* heavy){
        for(ImFont* to:{text,bold}){if(!to||(to==bold&&bold==text))continue;
            auto* data=to==bold?file(folder+heavy):nullptr;if(!data)data=file(folder+plain);
            if(!data)continue;
            ImFontConfig c;c.MergeMode=true;c.DstFont=to;c.FontDataOwnedByAtlas=false;ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data->data(),int(data->size()),20,&c);}};
    if(need&t::Kana||(code=="ja"&&need&t::Han)){merge("YuGothM.ttc","YuGothB.ttc");have|=t::Kana;if(code=="ja")have|=t::Han;}
    if(need&t::Han&&!(have&t::Han)){merge("msyh.ttc","msyhbd.ttc");have|=t::Han;}
    if(need&t::Hangul){merge("malgun.ttf","malgunbd.ttf");have|=t::Hangul;}
    have|=need;}
}
