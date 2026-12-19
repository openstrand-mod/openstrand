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
/* ABI 2 (2026-11-25): data hand-over (park_data/claim_data), the resident's typed service table (services) and the
   module's service export (modfeat_call). ABI 3 (2026-12-19): the host hands over the game's real load address on every
   build and the name of the build ("steam", "epic", "xbox", image.h), so the module forms every address through that
   build's map (a Steam RVA is a place only the map can turn into this build's). A module of another ABI number is not
   loaded; host and module are always built together. */
#define MODFEAT_ABI 3u
/* The world as the resident reads it now, for the module's diagnostics (unitcensus: settled, thread). */
typedef struct modfeat_world {
    uint32_t size;
    uint8_t lab;        /* the lab's command files are on (puppet_probe): always 1 while a module is loaded */
    uint8_t thread;     /* this call runs on the game thread inside its tick */
    uint8_t settled;    /* a world is loaded and no load, Game Over or page covers it (the resident's own gate) */
    uint8_t porter_known;
    uint64_t porter;    /* the porter's entity, 0 unknown */
    double porter_at[3];/* game axes, when porter_known */
} modfeat_world;
/* One family's spawner of the spawn registry (spawnreg.h Backend), the resident's: the ops and the functions it has. */
enum {
    MODFEAT_SPAWN_LOAD=1, MODFEAT_SPAWN_LOADED=2, MODFEAT_SPAWN_UNLOAD=3, MODFEAT_SPAWN_PLACE=4, MODFEAT_SPAWN_ALIVE=5,
    MODFEAT_SPAWN_COMING=6, MODFEAT_SPAWN_RELEASE=7, MODFEAT_SPAWN_REFUSED=8
};
enum {
    MODFEAT_HAS_PLACE=1u<<0, MODFEAT_HAS_ALIVE=1u<<1, MODFEAT_HAS_COMING=1u<<2, MODFEAT_HAS_RELEASE=1u<<3,
    MODFEAT_HAS_REFUSED=1u<<4, MODFEAT_HAS_LOAD=1u<<5, MODFEAT_HAS_LOADED=1u<<6, MODFEAT_HAS_UNLOAD=1u<<7,
    MODFEAT_POOLED=1u<<8
};
/* One call of the resident's Exec for bossapi's Director (bossapi.h Exec), the op; a step tells the module which of
   them the resident's Exec has as bits 1u<<op. */
enum {
    MODFEAT_BOSS_LOAD=1, MODFEAT_BOSS_LOADED=2, MODFEAT_BOSS_UNLOAD=3, MODFEAT_BOSS_SPAWN=4, MODFEAT_BOSS_ENTITY=5,
    MODFEAT_BOSS_FIGHTING=6, MODFEAT_BOSS_END=7, MODFEAT_BOSS_WHALEFIX=8, MODFEAT_BOSS_ANCHOR=9, MODFEAT_BOSS_ANCHORED=10
};
/* The resident's services (version 1 of the table). Each call is the resident acting for the module: the module decides,
   the resident's guarded native code acts. Bytes in and out are the spawn registry's wire form (spawnwire.h); a reply
   stays valid until the next call into the host. */
typedef struct modfeat_services {
    uint32_t size, version;
    /* 1 read; 0 no world (a game-free host). */
    int (*world)(void* ctx, modfeat_world* out);
    /* The functions family (spawnkinds Family 0..3) has here (MODFEAT_HAS_*, MODFEAT_POOLED); 0: no spawner. */
    uint32_t (*spawner_has)(void* ctx, uint32_t family);
    /* One op of a family's spawner on the request `in` (spawnwire.h request); the reply in *out. 1 answered; 0 refused
       by the host (no such spawner or op, bad request); -1 the spawner failed (the reply's text says why). */
    int (*spawner)(void* ctx, uint32_t family, uint32_t op, const void* in, uint64_t n, const void** out, uint64_t* out_n);
    /* Free weapon slots of the game's 288, -1 unreadable; the census line about them (-1: the host has none). */
    int64_t (*weapon_slots)(void* ctx);
    int32_t (*slots_text)(void* ctx, char* out, uint32_t cap);
    /* One op of the resident's Exec (MODFEAT_BOSS_*) on the request `in` (bossfront.h Request), valid only during the
       Director's step the resident asked of the module; the reply in *out. 1 answered, 0 refused, -1 failed (why). */
    int (*boss)(void* ctx, uint32_t op, const void* in, uint64_t n, const void** out, uint64_t* out_n);
} modfeat_services;
#define MODFEAT_SERVICES_VERSION 1u
typedef struct modfeat_host {
    uint32_t size, abi;
    void* ctx;
    uint64_t image_base;  /* the game executable's load address on every build (0 in a game-free host); never add an RVA to it
                             directly: the module forms an address with the build's map (build below) */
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
    /* ABI 2. Hand-over of bytes (a feature's whole state): kind as park; data at most 16 MiB, 64 MiB in all.
       claim_data calls each(user, key, data, n) for every entry of kind+schema, removes them, returns their count. */
    int (*park_data)(void* ctx, const char* kind, uint32_t schema, uint64_t key, const void* data, uint64_t n);
    uint32_t (*claim_data)(void* ctx, const char* kind, uint32_t schema,
                           void (*each)(void* user, uint64_t key, const void* data, uint64_t n), void* user);
    const modfeat_services* services;
    /* ABI 3. The build the resident runs in: "steam" (the pinned build, also in a game-free host), "epic" or "xbox"
       (the maps of image.h). Valid from modfeat_attach until modfeat_detach returns. */
    const char* build;
} modfeat_host;
typedef struct modfeat_info {
    uint32_t size, abi;
    const char* name;   /* e.g. "labfeat" */
    const char* build;  /* free text the module chooses: its version, a build stamp */
} modfeat_info;
/* All seven are required; a module missing one, or with another abi or info size, is not loaded. */
MODFEAT_API const modfeat_info* modfeat_describe(void);
MODFEAT_API int modfeat_attach(const modfeat_host* host);  /* 1 attached; 0 refused (it holds nothing then) */
MODFEAT_API int modfeat_command(const char* verb_args);    /* 1 handled, 0 not this module's verb, -1 handled and failed */
MODFEAT_API void modfeat_tick(uint64_t now_ms);
MODFEAT_API int modfeat_quiesce(void);                     /* 1 at a safe point to detach */
MODFEAT_API int modfeat_detach(void);                      /* 1 everything released or parked; never called again */
/* ABI 2: a service the module offers the resident (e.g. "spawnreg.place" while it holds the spawn registry), on bytes.
   *out stays valid until the next call into the module. 1 done, 0 not this module's service, -1 done and failed. */
MODFEAT_API int modfeat_call(const char* service, const void* in, uint64_t n, const void** out, uint64_t* out_n);
typedef const modfeat_info* (*modfeat_describe_fn)(void);
typedef int (*modfeat_attach_fn)(const modfeat_host*);
typedef int (*modfeat_command_fn)(const char*);
typedef void (*modfeat_tick_fn)(uint64_t);
typedef int (*modfeat_quiesce_fn)(void);
typedef int (*modfeat_detach_fn)(void);
typedef int (*modfeat_call_fn)(const char*, const void*, uint64_t, const void**, uint64_t*);
#ifdef __cplusplus
}
#endif
