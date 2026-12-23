#pragma once
// Players this one does not want to hear: their text chat, quick chat, pings and invitations to play are left out in his game, and only there. Kept in
// mod/silenced.txt, a line each: the player's number on the server and the name he had. What belongs to playing together (a rescue, a hand-over, a run he
// is in with them) goes on. Pure.
#include "../common/utf8.h"
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
namespace mod::quietlist {
constexpr size_t Most=500;
class List {
public:
    List()=default;
    explicit List(const std::string& text){
        for(size_t at=0;at<text.size()&&names_.size()<Most;){size_t e=text.find('\n',at);if(e==std::string::npos)e=text.size();
            const std::string l=text.substr(at,e-at);at=e+1;char* end=nullptr;const uint64_t id=std::strtoull(l.c_str(),&end,10);
            if(!id||!end||*end!=' ')continue;
            names_[id]=unicode::playerTextOf(end+1,32);}}
    std::string text() const {std::string o;for(auto& [id,name]:names_)o+=std::to_string(id)+" "+name+"\n";return o;}
    bool has(uint64_t id) const {return id&&names_.count(id);}
    // Silenced, or heard again. false: the list is full, or that is nobody.
    bool turn(uint64_t id,const std::string& name){
        if(!id)return false;
        if(names_.erase(id))return true;
        if(names_.size()>=Most)return false;
        names_[id]=unicode::playerTextOf(name,32);return true;}
    std::set<uint64_t> ids() const {std::set<uint64_t> v;for(auto& n:names_)v.insert(n.first);return v;}
    size_t size() const {return names_.size();}
private:
    std::map<uint64_t,std::string> names_;
};
}
