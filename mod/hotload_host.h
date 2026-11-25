#pragma once
// Feature-module hot reload, the resident host (docs/design/hot-reload.md): loads, reloads and unloads the feature
// module through a Loader, serves the module's C ABI (modfeat_abi.h) from the resident's services, and owns the patch
// and hand-over tables (hotload.h) for the whole process. The resident mod creates one Host (lab builds, puppet_probe)
// and calls command() for each puppet.cargo line and tick() once per game-thread tick. The Host is never destroyed
// while a module is loaded except at process exit (no unload in a destructor: the game may still run patched code).
//
// Lines in the mod log (prefix FEAT): `FEAT loaded ...` / `FEAT reloaded ...` / `FEAT unloaded ...` on success,
// `FEAT reload failed: OUTCOME: why` / `FEAT unload failed: ...` otherwise, `FEAT status ...` for featstatus.
#include "hotload.h"
#include "modfeat_abi.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace mod::hotload {
struct Image {void* handle=nullptr;uint64_t base=0,size=0;std::filesystem::path path;};
// The operating system's part. The native one is LoadLibraryExW/FreeLibrary on Windows, dlopen/dlclose elsewhere.
struct Loader {
    virtual ~Loader()=default;
    virtual bool copy(const std::filesystem::path& from,const std::filesystem::path& to,std::string& why)=0;  // never overwrites
    virtual bool remove(const std::filesystem::path&)=0;
    virtual std::vector<std::string> list(const std::filesystem::path& folder)=0;   // file names
    virtual bool load(const std::filesystem::path&,Image&,std::string& why)=0;
    virtual void* symbol(const Image&,const char* name)=0;
    virtual bool unload(Image&)=0;   // true only when the image is no longer in the process
};
std::unique_ptr<Loader> nativeLoader();
// Code patches in this process: Windows makes the page writable, copies, restores the protection and flushes the
// instruction cache; elsewhere (the game-free host) a plain copy. read() is the given guarded reader.
std::unique_ptr<Memory> processMemory(std::function<bool(uint64_t,void*,size_t)> read);
struct Services {
    std::function<void(const std::string&)> log;
    std::function<bool(const std::string& file,const std::string& verbArgs)> post;
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t,const void*,size_t)> write;   // may be empty: module writes refused
    std::function<uint64_t()> now;
    uint64_t imageBase=0;
};
// The line a puppet.cargo command carries without its stamp: "VERB ARGS" when the last word is `stamp`, else "".
std::string unstamped(const std::string& line,const std::string& stamp);
class Host final : private Backend {
public:
    Host(Loader&,Memory&,Services,std::filesystem::path folder,std::string stamp);
    ~Host() override;
    Host(const Host&)=delete;Host& operator=(const Host&)=delete;
    // "VERB ARGS" of one lab command. The resident's verbs: `reload [NAME]`, `featunload`, `featstatus`; anything else
    // is offered to the loaded module. true: one of them took it.
    bool command(const std::string& verbArgs);
    void tick(uint64_t nowMs);
    Phase phase() const {return machine_.phase();}
    uint64_t generation() const {return machine_.generation();}
    Outcome last() const {return last_;}
    const PatchTable& patches() const {return patches_;}
    const HandOver& handOver() const {return handOver_;}
    std::string status() const;
    std::string moduleBuild() const {return build_;}
    std::string currentFile() const {return current_.image.path.filename().string();}
private:
    struct Module {
        Image image;
        modfeat_describe_fn describe=nullptr;modfeat_attach_fn attach=nullptr;modfeat_command_fn command=nullptr;
        modfeat_tick_fn tick=nullptr;modfeat_quiesce_fn quiesce=nullptr;modfeat_detach_fn detach=nullptr;
        std::string name,build;
    };
    // Backend
    bool stage(const std::string& source,std::string& why) override;
    void discard() override;
    bool quiesce() override;
    bool detach() override;
    void image(uint64_t& base,uint64_t& size) const override;
    bool unload() override;
    bool attach(std::string& why) override;
    void reload(const std::string& source);
    void unloadModule();
    void sweep();
    void say(const std::string& line);
    struct Call {Machine& m;explicit Call(Machine& x):m(x){m.enter();}~Call(){m.leave();}};
    // The C ABI the module sees.
    static void cLog(void*,const char*);
    static int cPost(void*,const char*,const char*);
    static int cRead(void*,uint64_t,void*,uint64_t);
    static int cWrite(void*,uint64_t,const void*,uint64_t);
    static uint32_t cPatch(void*,const char*,uint64_t,const uint8_t*,uint32_t,const uint8_t*);
    static int cUnpatch(void*,uint32_t);
    static int cPark(void*,const char*,uint32_t,uint64_t,const uint64_t*,const char*);
    static uint32_t cClaim(void*,const char*,uint32_t,void (*)(void*,uint64_t,const uint64_t*,const char*),void*);
    static uint64_t cNow(void*);
    Loader& loader_;Memory& memory_;Services services_;std::filesystem::path folder_;std::string stamp_;
    PatchTable patches_;HandOver handOver_;Machine machine_;modfeat_host api_{};
    Module current_,candidate_;bool loaded_=false,staged_=false;
    uint64_t loads_=0;size_t parked_=0;Outcome last_=Outcome::Refused;std::string build_;
};
}
