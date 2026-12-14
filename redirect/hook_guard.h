#pragma once
// Re-entry guard for the proxy's import hooks. A hook that faults runs the game's own exception handler on top of
// the fault; when that handler calls the hooked API again (the game's crash code looks functions up with
// GetProcAddress) the second call faults the same way and the stack runs out after hundreds of rounds (tester crash
// records, 2026-11: ~846 repeats). A call made while this thread is already inside the hook, or while the process
// ends (ntdll's RtlDllShutdownInProgress), skips the hook's own work and goes straight to the real API.
// The depth is per thread and the scope releases it when the stack unwinds past the hook.
namespace redirect {
inline thread_local unsigned hook_depth=0;
class HookScope {
    bool nested_;
public:
    explicit HookScope(bool exiting=false) noexcept {
#ifdef MUTANT_HOOK_GUARD_OFF
        nested_=false;(void)exiting;
#else
        nested_=hook_depth!=0||exiting;
#endif
        ++hook_depth;
    }
    ~HookScope() {--hook_depth;}
    HookScope(const HookScope&)=delete;
    HookScope& operator=(const HookScope&)=delete;
    // True: pass the call to the real API without reading or writing any of the proxy's data.
    bool nested() const noexcept {return nested_;}
};
}
