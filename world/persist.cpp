#include "persist.h"
#include <cstdio>
#include <chrono>
#include <mutex>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace world::persist {
Faults testFaults;
namespace {
bool flushToDisk(std::FILE* f){
#ifdef _WIN32
    return _commit(_fileno(f))==0;
#else
    return fsync(fileno(f))==0;
#endif
}
// The rename itself on the disk: the folder that holds the file is flushed too (POSIX; Windows' MOVEFILE_WRITE_THROUGH).
void flushFolder(const std::string& path){
#ifndef _WIN32
    const auto slash=path.find_last_of('/');const std::string folder=slash==std::string::npos?".":slash==0?"/":path.substr(0,slash);
    const int d=open(folder.c_str(),O_RDONLY|O_DIRECTORY);if(d>=0){(void)fsync(d);close(d);}
#else
    (void)path;
#endif
}
bool moveOver(const std::string& from,const std::string& to){
    if(testFaults.rename)return false;
#ifdef _WIN32
    return MoveFileExA(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return std::rename(from.c_str(),to.c_str())==0;   // replaces `to` in one step
#endif
}
}
bool replaceFile(const std::string& path,const std::string& text,size_t maxBytes,std::string& why){
#ifndef MUTANT_PERSIST_SIZE
    if(text.size()>maxBytes){why="the file would be "+std::to_string(text.size())+" bytes, over the "+std::to_string(maxBytes)+" it may have";return false;}
#else
    (void)maxBytes;
#endif
    const std::string tmp=path+".tmp";
    std::FILE* f=std::fopen(tmp.c_str(),"wb");
    if(!f){why="cannot write "+tmp;return false;}
    const size_t want=text.size()<testFaults.writeAfter?text.size():testFaults.writeAfter;
    // Every step is checked, the last ones too: a full disk often shows only when the data is flushed or closed.
    bool good=std::fwrite(text.data(),1,want,f)==want&&want==text.size();
    good=std::fflush(f)==0&&good;
    good=good&&flushToDisk(f);
    good=std::fclose(f)==0&&good;
#ifndef MUTANT_PERSIST_UNCHECKED
    if(!good){std::remove(tmp.c_str());why="writing "+tmp+" failed (is the disk full?)";return false;}
#endif
#ifdef MUTANT_PERSIST_REMOVE_FIRST
    std::remove(path.c_str());
#endif
    // Never removed first: until the rename the old file is there, after it the new one.
    if(!moveOver(tmp,path)){std::remove(tmp.c_str());why="cannot replace "+path+" with "+tmp;return false;}
    flushFolder(path);
    return true;
}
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
