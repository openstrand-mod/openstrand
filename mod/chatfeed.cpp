#include "chatfeed.h"
#include <algorithm>
namespace mod::chat {
void Feed::add(std::string name,std::string text,uint32_t color){
    lines_.push_back({std::move(name),std::move(text),color,-1});
    if(lines_.size()>Keep)lines_.pop_front();}
void Feed::look(bool shows,double at){
    if(!shows)return;
    for(auto& l:lines_)if(l.at<0)l.at=at;}
bool Feed::any(double at) const {return std::any_of(lines_.begin(),lines_.end(),[&](const overlay::Chat::Line& l){return l.at<0||at-l.at<overlay::ChatSeconds;});}
overlay::Chat Feed::picture(bool typing,const std::string& text,size_t left,double at) const {
    overlay::Chat c;c.typing=typing;const size_t most=typing?Long:Short;
    for(size_t i=lines_.size();i--&&c.lines.size()<most;){const auto& l=lines_[i];
        if(l.at<0)continue;                                                               // its moment has not come
#ifndef MUTANT_CHATFEED_STAYS
        if(!typing&&at-l.at>=overlay::ChatSeconds)break;
#endif
        c.lines.insert(c.lines.begin(),l);}
    if(typing){c.text=text;c.left=left;c.keys={{"Enter","Send"},{"Esc","Cancel"}};}
    c.on=typing||!c.lines.empty();return c;}
std::vector<overlay::Chat::Line> Feed::unseen(){
    std::vector<overlay::Chat::Line> v;for(auto& l:lines_)if(l.at<0)v.push_back(l);
    lines_.erase(std::remove_if(lines_.begin(),lines_.end(),[](const overlay::Chat::Line& l){return l.at<0;}),lines_.end());return v;}
}
