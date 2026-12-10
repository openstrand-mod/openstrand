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
#include <string_view>
#include <vector>
#ifdef _WIN32
#include "win_include.h"
#include <io.h>
#else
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
// Test-only faults: a write that fails after this many bytes (a full disk), a move that fails.
struct FileFaults {size_t writeAfter=SIZE_MAX;bool move=false;};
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
inline bool moveOver(const std::filesystem::path& from,const std::filesystem::path& to){
    if(fileFaults().move)return false;
#ifdef _WIN32
    return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return std::rename(from.c_str(),to.c_str())==0;   // replaces `to` in one step
#endif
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
    if(!detail::moveOver(tmp,path)){std::filesystem::remove(tmp,ec);why="cannot replace "+path.u8string()+" with "+tmp.u8string();return false;}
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
