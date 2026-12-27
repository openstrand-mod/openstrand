#pragma once
// Portable shared-story client. Only `download` writes, and only to the caller's temporary file. Returned bytes are
// complete, checksum checked checkpoints; playthroughs.h takeHostSave re-signs the host account id for the receiver.
#include <functional>
#include "strand.h"
#include "saves.h"
#include "../world/storysave_format.h"
namespace launcher::storysave {
using Meta=world::storysave::Meta;
using Fetch=strand::Transport;
constexpr int64_t UploadInterval=120;
inline constexpr const char* DefaultStart="host_first";
// The caller identifies the target from the server policy first (strand::identify). No public listing exists.
bool describe(const strand::Target&,const Fetch&,Meta&,std::string& why);
struct Download { bool ok=false;std::string bytes,message; };
// Resumes the caller's temporary file at its current length, retries a lost/truncated range, pins the generation,
// and rechecks metadata before returning. `minimumGeneration` is the newest generation the caller already knows.
// `progress` (optional) is called with the bytes held and the total after each range; returning false cancels with the
// message "Cancelled." and keeps the temporary file, so the next call resumes.
Download download(const strand::Target&,const Fetch&,const Meta&,const std::filesystem::path& temp,int64_t minimumGeneration=0,
                  const std::function<bool(int64_t,int64_t)>& progress={});
// The same transfer for any save a server hands out in ranges (the group's save, groupflow.h). `call` is asked with player, generation, offset
// and size; `present` looks again whether the server still has exactly this one.
struct Ranged { std::string call;int64_t generation=0,size=0;std::string hash;std::function<bool()> present; };
Download ranged(const strand::Target&,const Fetch&,const Ranged&,const std::filesystem::path& temp,const std::function<bool(int64_t,int64_t)>& progress={});
// One call under /coop/, tried again when the connection or the server falters. False: `h` holds the server's refusal, if there was one.
bool exchange(const strand::Target&,const Fetch&,const std::string& method,const std::string& call,const std::string& body,strand::Http& h,std::string& why);
// Connects through owner::connect and signs every chunk with the owner key, even under identity none. Resending the
// same fingerprint is a no-op. Generation comes from describe/put's next_generation (not a wall clock).
bool put(strand::Target,const Fetch&,const saves::Checkpoint&,int64_t generation,Meta&,std::string& why,const json::Value& coverage={});
bool remove(strand::Target,const Fetch&,std::string& why);
bool forgetFinished(strand::Target,const Fetch&,std::string& why);
// The host's launcher tells the server whether the host plays the group's one shared story (true) or each player their own (false), with the
// owner's key. True also when the server keeps no story save (nothing to tell). A first-time joiner reads it (Description::hostShared).
bool announceStyle(strand::Target,const Fetch&,bool shared,std::string& why);
struct Description { Meta save;int64_t nextGeneration=1;std::optional<Meta> finished;bool hostShared=false; };   // hostShared: the host's launcher said the host plays the group's one shared story (announceStyle)
bool describe(const strand::Target&,const Fetch&,Description&,std::string& why);
class Publisher {
    std::filesystem::path previous_;uintmax_t size_=0;std::filesystem::file_time_type time_{};std::string hash_;
    bool observed_=false,attempted_=false;int64_t last_=0;
public:
    // Call twice on the newest checkpoint's actual file. Both looks must agree in size, mtime and bytes, and match
    // saves::newest's checkpoint. While running, offers at most once per two minutes; exit bypasses that interval.
    std::optional<saves::Checkpoint> newestToPublish(const saves::Checkpoint&,const std::filesystem::path& file,const Meta& server,
                                                    int64_t now,bool gameRunning,bool onExit=false);
};
}
