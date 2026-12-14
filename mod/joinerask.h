#pragma once
// The joiner's question as a dialog of the game's own (docs/design/joiner-cargo.md, storydialog.h): "You joined with a copy of the host's
// cargo (N items)" with three buttons. The case ledger core says what is asked (Core::question); this turns it into the dialog wanted now
// and the dialog's outcome into the answer the core sends. Game-free. The safe answer (keep the copy) is the last button, the one the game
// focuses when the dialog opens; backing out is "later" (the question stays open and is asked again after a while); the question's own time
// ending closes it with the outcome Timeout, which is the answer `timeout` (the server's fallback decides).
#include "caseledger.h"
#include "storydialog.h"
#include <string>
#include <vector>
namespace mod::joinerask {
constexpr uint64_t LaterMs=15000;   // after "later", the dialog is not wanted again for this long
std::string title(const caseledger::Core::Question&,uint64_t now);
std::vector<std::string> rows(const caseledger::Core::Question&);   // 0: story cargo only (order), 1: remove the copies the host already carries (merge), 2: keep (host)
class Asker {
public:
    // The dialogs wanted now: none when nothing is asked, or the player put it off a moment ago.
    std::vector<storydialog::Want> wants(const caseledger::Core::Question&,uint64_t now);
    // The outcome of a dialog of ours: the answer for Core::answer ("" when it was only put off or is not ours).
    std::string answered(const storydialog::Result&,uint64_t now);
    static bool ours(const std::string& id){return id.rfind("joiner:ask:",0)==0;}
private:
    uint64_t laterUntil_=0,laterId_=0;
};
}
