#pragma once
// The one way every tree replaces a file it owns (the world file, the launcher's settings, story saves, caches): the
// text is written to `path`.tmp, flushed to the disk, then moved over `path` in one step (and the folder flushed, where
// the system allows). A crash, a power loss or a full disk at any moment leaves the old file or the new one, never a
// missing or cut one: every step is checked, the flush and the close too (a full disk often shows only there).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <cerrno>
#include <string_view>
#include <vector>
#ifdef _WIN32
#include "win_include.h"
#include <io.h>
#else
#include <chrono>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#endif
namespace common {
#ifdef _WIN32
// Publishes a completed dump without replacing an existing dump or allocating
// in the crash recorder. On failure, the caller can read GetLastError.
inline BOOL publishNewFile(const wchar_t* temporary,const wchar_t* path){
    return MoveFileExW(temporary,path,0);
}
#endif
// Test-only faults: a write that fails after this many bytes (a full disk), a move that fails for good, or the first
// `moveBlocked` moves that fail with `moveBlockedCode` as a lock held by another program would (a sharing violation);
// `moveTries` counts the moves tried.
struct FileFaults {size_t writeAfter=SIZE_MAX;bool move=false;unsigned moveBlocked=0;unsigned long moveBlockedCode=32;unsigned moveTries=0;};
inline FileFaults& fileFaults(){static FileFaults f;return f;}
namespace detail {
inline bool flushToDisk(std::FILE* f){
#ifdef _WIN32
    return _commit(_fileno(f))==0;
#else
    return fsync(fileno(f))==0;
#endif
}
inline void flushFolder(const std::filesystem::path& path){
#ifndef _WIN32
    auto folder=path.parent_path();if(folder.empty())folder=".";
    const int d=open(folder.c_str(),O_RDONLY|O_DIRECTORY);if(d>=0){(void)fsync(d);close(d);}
#else
    (void)path;   // MOVEFILE_WRITE_THROUGH: the move is on the disk when it returns
#endif
}
// One try at the move: `code` is the system's error number (GetLastError on Windows, errno elsewhere), and `busy` says
// the file is held by another program for the moment (a sharing or lock violation, or access denied: the virus
// scanner, the indexer, a sync client or a game that has just read it), which a short wait may cure.
struct MoveResult {bool ok=false;bool busy=false;unsigned long code=0;};
inline MoveResult moveOnce(const std::filesystem::path& from,const std::filesystem::path& to){
    FileFaults& f=fileFaults();++f.moveTries;
    if(f.move)return {false,false,1};
    if(f.moveBlocked>0){--f.moveBlocked;return {false,true,f.moveBlockedCode};}
#ifdef _WIN32
    if(MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return {true,false,0};
    const DWORD e=GetLastError();
    return {false,e==ERROR_SHARING_VIOLATION||e==ERROR_LOCK_VIOLATION||e==ERROR_ACCESS_DENIED,e};
#else
    if(std::rename(from.c_str(),to.c_str())==0)return {true,false,0};   // replaces `to` in one step
    return {false,false,(unsigned long)errno};
#endif
}
// Moves `from` over `to`. A target held by another program for a moment is tried again a few times (about 1.2 s in all,
// then the last error is given); a read-only target (Windows refuses to replace one) has the flag cleared once. Never
// removes the target first. The error number of the last try is in `code`.
inline bool moveOver(const std::filesystem::path& from,const std::filesystem::path& to,unsigned long& code){
    constexpr int Tries=7;constexpr int WaitMs=200;
#ifdef _WIN32
    bool readOnlyCleared=false;
#endif
    for(int attempt=0;attempt<Tries;++attempt){
        const MoveResult r=moveOnce(from,to);
        code=r.code;
        if(r.ok)return true;
#ifdef _WIN32
        if(!readOnlyCleared&&r.code==ERROR_ACCESS_DENIED){
            const DWORD a=GetFileAttributesW(to.c_str());
            if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_READONLY)){readOnlyCleared=true;SetFileAttributesW(to.c_str(),a&~DWORD(FILE_ATTRIBUTE_READONLY));continue;}
        }
#endif
#ifndef MUTANT_FILE_NO_RETRY
        if(!r.busy||attempt+1==Tries)return false;
#ifdef _WIN32
        Sleep(WaitMs);   // (the MinGW threads of the release build have no std::this_thread)
#else
        std::this_thread::sleep_for(std::chrono::milliseconds(WaitMs));
#endif
#else
        (void)WaitMs;return false;
#endif
    }
    return false;
}
}
// Replaces `path` with `parts` one after the other (a big file written without first joining it).
inline bool replaceFileParts(const std::filesystem::path& path,const std::vector<std::string_view>& parts,std::string& why,size_t maxBytes=SIZE_MAX){
    size_t total=0;for(auto p:parts)total+=p.size();
#ifndef MUTANT_FILE_SIZE
    if(total>maxBytes){why="the file would be "+std::to_string(total)+" bytes, over the "+std::to_string(maxBytes)+" it may have";return false;}
#else
    (void)maxBytes;
#endif
    auto tmp=path;tmp+=".tmp";
#ifdef _WIN32
    std::FILE* f=_wfopen(tmp.c_str(),L"wb");
#else
    std::FILE* f=std::fopen(tmp.c_str(),"wb");
#endif
    if(!f){why="cannot write "+tmp.u8string();return false;}
    bool good=true;size_t written=0;
    for(auto p:parts){
        const size_t room=fileFaults().writeAfter>written?fileFaults().writeAfter-written:0,want=p.size()<room?p.size():room;
        good=good&&std::fwrite(p.data(),1,want,f)==want&&want==p.size();written+=want;}
    good=std::fflush(f)==0&&good;
    good=good&&detail::flushToDisk(f);
    good=std::fclose(f)==0&&good;
    std::error_code ec;
#ifndef MUTANT_FILE_UNCHECKED
    if(!good){std::filesystem::remove(tmp,ec);why="writing "+tmp.u8string()+" failed (is the disk full?)";return false;}
#endif
#ifdef MUTANT_FILE_REMOVE_FIRST
    std::filesystem::remove(path,ec);
#endif
    // Never removed first: until the move the old file is there, after it the new one.
    unsigned long code=0;
    if(!detail::moveOver(tmp,path,code)){std::filesystem::remove(tmp,ec);why="cannot replace "+path.filename().u8string()+" (system error "+std::to_string(code)+(code==32||code==33?", another program has it open":code==5?", access denied":"")+")";return false;}
    detail::flushFolder(path);
    return true;
}
// Replaces `path` with `text`. False with `why`, and `path` as it was, when the text is over `maxBytes` or any step
// fails; the .tmp is not left behind.
inline bool replaceFile(const std::filesystem::path& path,const std::string& text,std::string& why,size_t maxBytes=SIZE_MAX){
    return replaceFileParts(path,{std::string_view(text)},why,maxBytes);}
// The same, for callers that report a failure by exception.
inline void replaceFileOrThrow(const std::filesystem::path& path,const std::string& text,size_t maxBytes=SIZE_MAX){
    std::string why;if(!replaceFile(path,text,why,maxBytes))throw std::runtime_error(why);}
}
