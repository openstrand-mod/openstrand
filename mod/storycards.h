#pragma once
// Two cards of the group story display (config `story_panel`; docs/reference/features/story-panel.md), built from the group story
// state document (../world/storystate.h) and a few facts, no game and no clock:
//  - the hand-in card: while this porter is at the delivery terminal's menu with a shared story order that still has something
//    missing, what is on his back, what friends delivered, what is missing and where, and what Confirm will do
//    under the group's rule (allow: finishes for him; ask: asks the group, then confirm again; all: will not finish). Only on the pages where he
//    hands in (Facts::handPage), and not when nobody else has the order;
//  - the vote card: while a group cutscene vote runs, how many voted and are needed, who voted, the time left, and the keys; for a
//    short moment after the group decided, "Skipping for everyone".
// Both sit in the right third of the screen (the terminal's own list is left and centre). Whether the HUD draws over the terminal's
// menu and over a cutscene movie is not known without the game: each card has its own switch (storypanel.h Facts::cardTerminal,
// cardCutscene; config story_card_terminal, story_card_cutscene) and its own fact, so a live run can answer it.
#include "storypanel.h"
#include <array>
namespace mod::storycards {
using Rows=std::vector<std::u16string>;
constexpr size_t CardVisible=56;               // characters a reader sees in one row (a card is 680 canvas pixels wide)
constexpr size_t HandRows=6,VoteRows=3;
constexpr int64_t DecidedMs=1500;              // how long "Skipping for everyone" is shown
// Is each card drawn now? The hand-in card: in the world with the terminal's menu open on a page where he hands in, not over a load, a death, the pause menu or photo
// mode, and its switch on. The game's "an event stops the game" test (Facts::cutscene) is true at the terminal's menu itself, so it is not asked. The vote card: a group vote running, the same exceptions (a cutscene is the point), its switch on.
bool handCardShown(const storypanel::Facts&);
bool voteCardShown(const storypanel::Facts&);
// The order the hand-in card is about: the pending shared order of the document (storypanel::pendingOrder), else the first shared order
// under way here, so the card is there whenever the porter is at the terminal with a shared order (-1: none).
// Not one that is handed in somewhere else: at the terminal where it was taken the card asked for its cases (live gs31).
int handOrder(const json::Value& doc,const std::set<int64_t>& elsewhere={});
// Is a place where cargo is handed in another one than where the porter stands? Unknown places are never "elsewhere".
constexpr double HandInRange=100;
bool elsewhere(const std::array<double,3>& destination,const std::array<double,3>& porter);
// Why the hand-in card or the vote card is not drawn (a word for the log; empty: it is drawn).
std::string handWhy(const json::Value& doc,const storypanel::Facts&);
std::string voteWhy(const json::Value& doc,const storypanel::Facts&);
Rows handCardRows(const json::Value& doc,int order,bool roomy=false,bool partial=false,bool handing=true);   // partial: the terminal takes these cases as a part, the order stays open
// The vote card for the first cutscene vote of the document; `decidedMs` of the facts (>= 0: this game's vote is decided).
Rows voteCardRows(const json::Value& doc,const storypanel::Facts&);
struct Cards {Rows hand,vote;};
Cards cards(const json::Value& doc,const storypanel::Facts&);
}
