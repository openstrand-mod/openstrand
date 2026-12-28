#pragma once
// The group story display's content (config `story_panel`; docs/reference/features/story-panel.md): from one group story state
// document (../world/storystate.h, as mod_status story_state shows it) the rows of the order strip and of the group panel, and
// when each is shown. Drawn by hudtext.h with the game's own HUD text.
//
// The order strip is 2-3 short lines top-left under the game's order tracker, there while a shared order has something pending:
// the order and its cases, the cases by holder, and the one thing that matters most now (a question open, who the group waits
// for, what is missing). The group panel is held (config `story_panel_key`): every order with its cases, the players, the rules
// in force, the open decisions with who answered and the time left, and what the group can do to proceed, with the player's own
// button glyph where the game's confirm applies.
//
// Colour is used sparingly (one named colour for what needs attention) and never alone: every state has its words.
// Pure: no game, no clock. Times come from the document (`deadline_s` is as of its read).
#include "../world/json.h"
#include <cstdint>
#include <set>
#include <string>
#include <vector>
namespace mod::storypanel {
constexpr unsigned DefaultKey=0x73;          // F4 held: unused by the game's recorded bindings and by the mod's keys (O is the player list's)
constexpr size_t StripVisible=78,PanelVisible=84,Roomy=220;   // characters a reader sees in one row
constexpr size_t PanelRows=24,StripRows=3;
constexpr const char* Attention="yellow";    // the one colour: a named style the game defines
constexpr const char* ConfirmGlyph="actc_Decide";   // the player's own confirm button (proven live)

// What the game is doing, from the mod's own reads.
struct Facts {
    bool inWorld=false,cutscene=false,loading=false,photoMode=false,dead=false;
    bool held=false;       // the panel's key is down
    bool paused=false;     // the pause menu is open (the panel still draws, over it; the strip is not shown)
    bool tracker=false;    // the game's own list of orders is on the screen (ui_native.h trackerShown): the strip waits, both stand top left
    // For the two cards (storycards.h): the terminal's menu is open (the game's TerminalOperation flags) and on a page
    // where cargo is handed in (ui.h handInPage; true while the page cannot be read), a group cutscene vote runs
    // (the vote's own scene, not the game's cutscene flag), how long ago this game's vote was decided (-1: it is not), and the two
    // switches that decide whether each card is drawn at all (config story_card_terminal, story_card_cutscene).
    bool terminal=false,handPage=true,cargoPage=false,voteScene=false;int64_t voteDecidedMs=-1;bool cardTerminal=true,cardCutscene=true;
    bool box=false;                // a box of the game is open on that page (ui.h dialogOpen): the hand-in card waits, both stand in the same place
    bool roomy=false;              // a card of the overlay shows the rows: it wraps, so names are whole
    bool handing=true;             // the terminal's page lists what it is about to hand in: before that nobody knows what Confirm does
    std::set<int64_t> partial;     // the orders the terminal's open page hands in as a part only (handin_gate.h Choice::Partial): nobody is asked
    std::set<int64_t> elsewhere;   // the orders handed in somewhere else than where this porter stands (storycards::elsewhere)
};
// Which of the two is shown now.
bool stripShown(const Facts&);
bool panelShown(const Facts&);

// Does a shared order of this game have something pending (a blocker, a question, a missing case)? -1: none, else its index.
int pendingOrder(const json::Value& doc);
// The strip's rows for order index `order` of the document (empty: none). The panel's rows (at most PanelRows).
std::vector<std::u16string> stripRows(const json::Value& doc,int order,bool roomy=false);
std::vector<std::u16string> panelRows(const json::Value& doc);
// Both for a document and the facts: empty when not shown.
struct Rows {std::vector<std::u16string> strip,panel;};
Rows rows(const json::Value& doc,const Facts&);

// The order as the game's own menus title it ("[Order No. 1] Smart Drug Delivery", else its kind), for the cards.
std::string orderTitle(const json::Value& order,bool whole=false);
// A name for display: cut to 16 characters, "a friend" when unknown.
std::string shortName(const std::string& name);
}
