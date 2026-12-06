#pragma once
// The mod log file (mod-<stamp>.log): one line per write, handed to the operating system at once and never flushed to the
// disk on the way. A write goes into the system's file cache, so a reader (the kit, a test, a player's text editor) sees
// it at once and a crash of the game keeps every line written before it; only a crash of the whole system can lose the
// last seconds. What it does not do any more is wait for the disk on every line (FlushFileBuffers), which held the game
// thread, and the network thread under the runtime lock, for milliseconds a line. The file is flushed once, at close.
//
// A write never throws: a line that cannot be written (a full disk, another program holding the file) is counted, and
// the first line that is written again is preceded by one line saying how many were lost. Thread-safe: whole lines
// never interleave.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace mod::modlog {
class File {
public:
    File()=default;File(const File&)=delete;File& operator=(const File&)=delete;
    ~File(){close();}
    // Creates the file; false if it exists or cannot be made.
    bool open(const std::filesystem::path& path){
        std::lock_guard<std::mutex> g(lock_);
#ifdef _WIN32
        handle_=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
#else
        handle_=::open(path.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
#endif
        return ready_();
    }
    bool ready() const {std::lock_guard<std::mutex> g(lock_);return ready_();}
    // One line (with its own newline). False when it was lost (counted).
    bool write(const char* s,size_t n) noexcept {
        std::lock_guard<std::mutex> g(lock_);
        if(!ready_())return false;
#ifndef MUTANT_MODLOG_SILENT_LOSS
        if(dropped_>told_){
            const std::string lost="LOG "+std::to_string(dropped_-told_)+" lines were lost: the log could not be written\n";
            if(!put_(lost.data(),lost.size())){++dropped_;return false;}
            told_=dropped_;
        }
#endif
        if(put_(s,n)){
#ifdef MUTANT_MODLOG_FLUSH_EACH
            flush_();
#endif
            return true;}
        ++dropped_;return false;
    }
    void close() noexcept {
        std::lock_guard<std::mutex> g(lock_);
        if(!ready_())return;
        flush_();
#ifdef _WIN32
        CloseHandle(handle_);handle_=INVALID_HANDLE_VALUE;
#else
        ::close(handle_);handle_=-1;
#endif
    }
    uint64_t dropped() const {std::lock_guard<std::mutex> g(lock_);return dropped_;}
    uint64_t flushes() const {std::lock_guard<std::mutex> g(lock_);return flushes_;}
#ifndef _WIN32
    // Tests: the log goes on through another descriptor (one that cannot be written, or a good one again).
    void adoptForTest(int fd){std::lock_guard<std::mutex> g(lock_);if(handle_!=-1)::close(handle_);handle_=fd;}
#endif
private:
    bool ready_() const {
#ifdef _WIN32
        return handle_!=INVALID_HANDLE_VALUE;
#else
        return handle_!=-1;
#endif
    }
    bool put_(const char* s,size_t n){
#ifdef _WIN32
        DWORD wrote=0;return WriteFile(handle_,s,DWORD(n),&wrote,nullptr)&&wrote==n;
#else
        return ::write(handle_,s,n)==static_cast<ssize_t>(n);
#endif
    }
    void flush_(){
        ++flushes_;
#ifdef _WIN32
        FlushFileBuffers(handle_);
#else
        ::fsync(handle_);
#endif
    }
    mutable std::mutex lock_;
#ifdef _WIN32
    HANDLE handle_=INVALID_HANDLE_VALUE;
#else
    int handle_=-1;
#endif
    uint64_t dropped_=0,told_=0,flushes_=0;
};
}
