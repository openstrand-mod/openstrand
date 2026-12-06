#pragma once
// The "changed since the last save" mark of the world, its jobs and its challenges. `dirty_=true` counts one change;
// a save takes the count with its snapshot and marks only those changes saved, so a change made while the file is
// being written stays unsaved and is written by the next save.
#include <cstdint>
namespace world {
class Dirty {
public:
    Dirty& operator=(bool changed){if(changed)++changes_;else saved_=changes_;return *this;}
    explicit operator bool() const {return changes_!=saved_;}
    uint64_t generation() const {return changes_;}
    // The changes up to `generation` (a snapshot's) are in the file now.
    void savedUpTo(uint64_t generation){
#ifndef MUTANT_SAVE_GENERATION
        if(generation>changes_)generation=changes_;
        if(generation>saved_)saved_=generation;
#else
        (void)generation;saved_=changes_;
#endif
    }
private:
    uint64_t changes_=0,saved_=0;
};
}
