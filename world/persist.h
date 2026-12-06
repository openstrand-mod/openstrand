#pragma once
// Writing the world file. A crash, a power loss or a full disk at any moment leaves the last good file or the new one,
// never a missing or cut one; a change made while the file is written is not lost (dirty.h); a file this server would
// refuse to load (MaxWorldFileBytes) is not written.
#include "world.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace world::persist {
// Replaces `path` with `text`: written to `path`.tmp, flushed to the disk, then renamed over `path` (and the folder
// flushed, where the system allows). False with `why`, and `path` as it was, when the text is over `maxBytes` or any
// step fails.
bool replaceFile(const std::string& path,const std::string& text,size_t maxBytes,std::string& why);
// One more part of the world file beside the world (challenges, jobs): whether it has unsaved changes, its snapshot
// with the change count it holds (a null value: not written), and the mark that the file holds it up to that count.
struct Part {
    const char* key;
    std::function<bool()> dirty;
    std::function<json::Value(uint64_t& generation)> snapshot;
    std::function<void(uint64_t generation)> saved;
};
struct Saved {bool tried=false,written=false;size_t bytes=0;std::string why;};
// One save of the world file if anything changed: one writer at a time; what changes meanwhile stays unsaved.
Saved saveWorld(const std::string& path,World&,const std::vector<Part>& parts);
// Test-only faults: a write that fails after this many bytes (a full disk), a rename that fails,
// and a call between the snapshot and the write (a change made meanwhile).
struct Faults {size_t writeAfter=SIZE_MAX;bool rename=false;std::function<void()> duringSave;};
extern Faults testFaults;
}
