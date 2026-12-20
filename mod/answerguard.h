#pragma once
// A broken online answer must not crash the game. The game reads its gateway's JSON answers with an event reader whose
// handler (game::AnswerReader, gamelayout.h) keeps a stack of the objects it is inside. Its "value" and "object ends"
// handlers use the top of that stack without looking whether there is one: an event that comes when the stack is empty
// reads 0x20 before a null pointer and the game dies on a worker thread (ds.exe+0x19e6052; seen with the server's
// rankings on, and without them). An answer whose first value comes before any `{` does it every time. game_offsets.md, "Online answers: the JSON reader".
//
// The mod puts its own functions into those two slots of the reader's one handler table. With an empty stack they set the
// reader's own skip counter so high that the game ignores the rest of that answer, as it does for an object it has no
// field for, and return; every other event goes to the game's handler unchanged. The request still ends the game's way.
// The handlers run on the game's workers: nothing here locks or logs, the runtime logs the count.
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::answerguard {
// True when the event must not reach the game's handler: the stack is empty and the reader is not skipping. Counts it and
// makes the reader skip the rest of its answer.
bool stray(void* handler);
uint64_t dropped();                             // answers cut short so far (one per answer: the rest of it is skipped)
const codepins::Table& pinTable();              // the two handlers, with the Xbox build's own bytes
std::string verify(const discovery::Sampler&);  // "" when both handlers and both slots are the game's, else why not
void install(discovery::Sampler&);              // throws when it cannot; at start-up, before the first answer
bool installed();
}
