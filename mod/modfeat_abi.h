#pragma once
/* The C ABI between the resident mod (mod.dll, hotload_host.h) and a reloadable feature module (modfeat.dll,
   modfeat.cpp). docs/design/hot-reload.md. Lab builds only: the resident loads a module only on the lab command
   `reload` (puppet_probe, never in a release build).

   Rules for a module (the loader checks what it can, the rest is the module's contract):
   - Every call comes from the resident on the game thread, inside the resident's own tick; never two at once.
   - No threads, no callbacks handed to the game or to Windows except through host->patch (the resident's patch
     table puts the game's bytes back before the module is unloaded). No DllMain work, no static constructors with
     side effects outside the module.
   - No exception crosses this boundary: every export catches everything.
   - Anything that must outlive the module (a spawned enemy's address and key, a timer) is parked with host->park in
     modfeat_detach and claimed back with host->claim in the next modfeat_attach. Parked data is plain numbers and
     text; never a pointer into the module.
   - The host pointer and every string the host hands over are valid only until the call returns, except `host`
     itself, which stays valid from modfeat_attach until modfeat_detach returns. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(_WIN32)
#define MODFEAT_API __declspec(dllexport)
#else
#define MODFEAT_API __attribute__((visibility("default")))
#endif
#define MODFEAT_ABI 1u
typedef struct modfeat_host {
    uint32_t size, abi;
    void* ctx;
    uint64_t image_base;  /* the game executable's base (0 in a game-free host) */
    uint64_t generation;  /* this module's load number in the process, from 1 */
    /* One line for the mod log (a trailing newline is added when missing). */
    void (*log)(void* ctx, const char* line);
    /* Posts "VERB ARGS" for one of the mod's command files (file "puppet.cargo", ...); the host adds the run's stamp.
       1 queued, 0 refused (queue full, bad line or file). A line posted to puppet.cargo is offered to the module
       again like any other: post only verbs the module does not handle itself, or it loops. */
    int (*post)(void* ctx, const char* file, const char* verb_args);
    /* Guarded copies from/to game memory. 1 done, 0 refused. write is for data; code goes through patch. */
    int (*read)(void* ctx, uint64_t address, void* out, uint64_t n);
    int (*write)(void* ctx, uint64_t address, const void* in, uint64_t n);
    /* Puts n (1..64) bytes at address through the resident's patch table; expect (n bytes, may be NULL) must equal
       the bytes there. Returns the patch id (> 0) or 0 (the reason is logged). Patches still in place when the module
       detaches are put back by the resident. */
    uint32_t (*patch)(void* ctx, const char* name, uint64_t address, const uint8_t* bytes, uint32_t n, const uint8_t* expect);
    int (*unpatch)(void* ctx, uint32_t id);
    /* Hand-over: kind 1..31 of [a-z0-9_], text at most 255 printable characters, words exactly 4. park: 1 kept.
       claim calls each(user, key, words, text) for every entry of kind+schema, removes them and returns their count. */
    int (*park)(void* ctx, const char* kind, uint32_t schema, uint64_t key, const uint64_t* words, const char* text);
    uint32_t (*claim)(void* ctx, const char* kind, uint32_t schema,
                      void (*each)(void* user, uint64_t key, const uint64_t* words, const char* text), void* user);
    uint64_t (*now_ms)(void* ctx);
} modfeat_host;
typedef struct modfeat_info {
    uint32_t size, abi;
    const char* name;   /* e.g. "labfeat" */
    const char* build;  /* free text the module chooses: its version, a build stamp */
} modfeat_info;
/* All six are required; a module missing one, or with another abi or info size, is not loaded. */
MODFEAT_API const modfeat_info* modfeat_describe(void);
MODFEAT_API int modfeat_attach(const modfeat_host* host);  /* 1 attached; 0 refused (it holds nothing then) */
MODFEAT_API int modfeat_command(const char* verb_args);    /* 1 handled, 0 not this module's verb, -1 handled and failed */
MODFEAT_API void modfeat_tick(uint64_t now_ms);
MODFEAT_API int modfeat_quiesce(void);                     /* 1 at a safe point to detach */
MODFEAT_API int modfeat_detach(void);                      /* 1 everything released or parked; never called again */
typedef const modfeat_info* (*modfeat_describe_fn)(void);
typedef int (*modfeat_attach_fn)(const modfeat_host*);
typedef int (*modfeat_command_fn)(const char*);
typedef void (*modfeat_tick_fn)(uint64_t);
typedef int (*modfeat_quiesce_fn)(void);
typedef int (*modfeat_detach_fn)(void);
#ifdef __cplusplus
}
#endif
