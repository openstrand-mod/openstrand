#pragma once
// The rules the crash recorders share (redirect/crash_record.cpp, crash_handler.h), pure and host-tested
// (crash_rules_test.cpp). Windows-free: the callers bring the facts (a name, whether the process is exiting).
//
// - A minidump is written to `<name>.partial` and renamed to `<name>` when it is complete, so a writer cut off half way (the
//   process ended under it) never leaves a `.dmp` that the launcher's crash card or a diagnostics export takes for a crash.
// - A fault while the process exits (ExitProcess has ended the other threads and runs the DLL detach, ntdll's
//   RtlDllShutdownInProgress is true) is neither logged nor dumped: the writer thread is gone, the log's lock may belong to a
//   thread that was ended, and waiting for the writer would hold the exit up.
//
// Idea from Stranded Together (native/mod/crash_dump.cpp@937adbe: the `.partial` rename and the exit check); re-written here.
#include <cstddef>

namespace crashrules {
inline constexpr wchar_t PartialSuffix[] = L".partial";
inline constexpr size_t PartialSuffixLength = 8;

// `name` plus ".partial" written to `out`. False, with `out` empty, when `name` is empty or the result does not fit.
inline bool partialName(const wchar_t* name, wchar_t* out, size_t capacity) noexcept {
    if (!out || !capacity) return false;
    out[0] = 0;
    if (!name || !name[0]) return false;
    size_t n = 0;
    while (name[n]) ++n;
    if (n + PartialSuffixLength + 1 > capacity) return false;
    for (size_t i = 0; i < n; ++i) out[i] = name[i];
#ifdef MUTANT_CRASH_PARTIAL_PLAIN
    out[n] = 0;   // mutant: the "partial" file has the final name
#else
    for (size_t i = 0; i <= PartialSuffixLength; ++i) out[n + i] = PartialSuffix[i];
#endif
    return true;
}

// A name that is the unfinished form of a dump (it ends in ".partial").
inline bool isPartial(const wchar_t* name) noexcept {
    if (!name) return false;
    size_t n = 0;
    while (name[n]) ++n;
    if (n <= PartialSuffixLength) return false;
    for (size_t i = 0; i < PartialSuffixLength; ++i)
        if (name[n - PartialSuffixLength + i] != PartialSuffix[i]) return false;
    return true;
}

// Whether a fault is recorded (log line, dump request) now. `processExiting`: RtlDllShutdownInProgress.
inline bool recordsFault(bool processExiting) noexcept {
#ifdef MUTANT_CRASH_EXIT_RECORDS
    (void)processExiting;
    return true;   // mutant: faults of the exit are recorded too
#else
    return !processExiting;
#endif
}
}  // namespace crashrules
