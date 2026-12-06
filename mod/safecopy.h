#pragma once
// A copy from memory that may go away under it, in this process, without a system call (discovery.cpp's reader of the
// game's memory). The copy is a few instructions of our own; a fault inside them (the page was freed, decommitted or made
// unreadable since the reader checked it) is caught by a handler that moves the faulting thread on to the copy's "failed"
// exit, so the copy returns false instead of the game crashing. ReadProcessMemory did the same as a kernel call on every
// read: about a microsecond each, hundreds of reads a tick.
//
// Windows: a vectored exception handler, added on the first install() and taken out when the module unloads. It acts
// only on an access violation, an in-page error or a guard-page hit whose instruction is inside the copy, and gives
// a guard page its guard back. Linux: a SIGSEGV/SIGBUS handler, for this file's own test only (the fake game never needs it).
#include <cstddef>

namespace mod::safecopy {
bool install();                                          // idempotent; false when the handler could not be added
bool copy(void* out,const void* from,size_t n);          // all n bytes, or false (out may hold part of them)
}
