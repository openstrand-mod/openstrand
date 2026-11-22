#include "commands.h"
namespace mod::commands {
std::string line(const std::string& verbAndArgs,const std::string& stamp){
    size_t a=verbAndArgs.find_first_not_of(' '),b=verbAndArgs.find_last_not_of(' ');
    if(a==std::string::npos||stamp.empty())return {};
    std::string body=verbAndArgs.substr(a,b-a+1);
    for(unsigned char c:body)if(c<0x20||c==0x7f)return {};
    for(unsigned char c:stamp)if(c<=0x20||c==0x7f)return {};
    return body+" "+stamp+"\n";
}
bool fileName(const std::string& f){
    if(f.size()<8||f.size()>32||f.compare(0,7,"puppet.")!=0)return false;
    for(size_t i=7;i<f.size();++i)if(f[i]<'a'||f[i]>'z')return false;
    return true;
}
bool Inbox::post(const std::string& file,const std::string& text,uint64_t now){
    if(!fileName(file)||text.empty()||text.size()>MaxLine||text.back()!='\n')return false;
    std::lock_guard<std::mutex> l(lock_);
    if(queue_.size()>=MaxQueued)return false;
    queue_.push_back({file,text,now});++posted_;return true;
}
bool Inbox::pending(const std::string& file) const {
    std::lock_guard<std::mutex> l(lock_);
    for(auto& e:queue_)if(e.file==file)return true;
    return false;
}
std::optional<std::string> Inbox::peek(const std::string& file) const {
    std::lock_guard<std::mutex> l(lock_);
    for(auto& e:queue_)if(e.file==file)return e.text;
    return std::nullopt;
}
std::optional<std::string> Inbox::take(const std::string& file){
    std::lock_guard<std::mutex> l(lock_);
    for(auto it=queue_.begin();it!=queue_.end();++it)if(it->file==file){
        auto text=std::move(it->text);
#ifndef MUTANT_COMMANDS_KEEP
        queue_.erase(it);
#endif
        ++taken_;return text;}
    return std::nullopt;
}
std::vector<Dropped> Inbox::expire(uint64_t now){
    std::lock_guard<std::mutex> l(lock_);std::vector<Dropped> out;
    for(auto it=queue_.begin();it!=queue_.end();)
        if(now>=it->at+TakeWithinMs){out.push_back({it->file,it->text});it=queue_.erase(it);}else ++it;
    return out;
}
size_t Inbox::size() const {std::lock_guard<std::mutex> l(lock_);return queue_.size();}
uint64_t Inbox::posted() const {std::lock_guard<std::mutex> l(lock_);return posted_;}
uint64_t Inbox::taken() const {std::lock_guard<std::mutex> l(lock_);return taken_;}
}
