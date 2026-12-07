#include "persist.h"
#include "../common/fileio.h"
#include <chrono>
#include <mutex>
namespace world::persist {
Faults testFaults;
bool replaceFile(const std::string& path,const std::string& text,size_t maxBytes,std::string& why){return common::replaceFile(path,text,why,maxBytes);}
Saved saveWorld(const std::string& path,World& w,const std::vector<Part>& parts){
    Saved out;
    bool any=w.dirty();for(auto& p:parts)any=any||p.dirty();
    if(path.empty()||!any)return out;
    static std::mutex one;std::lock_guard<std::mutex> g(one);
    out.tried=true;
    uint64_t worldAt=0;std::vector<uint64_t> partsAt(parts.size(),0);
    auto doc=w.snapshot(&worldAt);
    for(size_t i=0;i<parts.size();++i){auto v=parts[i].snapshot(partsAt[i]);if(!v.isNull())doc.set(parts[i].key,v);}
    if(testFaults.duringSave)testFaults.duringSave();
    const auto text=doc.dump();out.bytes=text.size();
    w.noteFileBytes(text.size());
    if(!replaceFile(path,text,MaxWorldFileBytes,out.why))return out;
    out.written=true;
    w.saved(worldAt);for(size_t i=0;i<parts.size();++i)parts[i].saved(partsAt[i]);
    return out;
}
Saver::Saver(std::function<void()> save,unsigned delayMs):save_(std::move(save)),delayMs_(delayMs){
    if(!delayMs_)return;
    thread_=std::thread([this]{
        std::unique_lock<std::mutex> g(lock_);
        while(!stopping_){
            wake_.wait_for(g,std::chrono::milliseconds(delayMs_),[this]{return stopping_;});
            if(stopping_)break;
            g.unlock();
#ifndef MUTANT_SAVER_NEVER
            save_();
#endif
            g.lock();}});
}
void Saver::stop(){
    // A second caller (a stop signal during the idle exit) waits until the first one's last save is written.
    std::lock_guard<std::mutex> once(stopLock_);
    {std::lock_guard<std::mutex> g(lock_);if(stopped_)return;stopped_=stopping_=true;}
    wake_.notify_all();
    if(thread_.joinable())thread_.join();
#ifndef MUTANT_SAVER_STOP_UNSAVED
    save_();
#endif
}
}
