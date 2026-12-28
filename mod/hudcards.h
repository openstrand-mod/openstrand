#pragma once
// The rows about a shared order (storypanel.h, storycards.h), finished and in the player's language (rowwords.h), as a card of the overlay: what the
// game's text elements were told with tags and brackets is colour and little marks there. Pure.
#include "overlay.h"
#include <string>
#include <vector>
namespace mod::hudcards {
std::vector<overlay::Bit> bits(const std::u16string& row,bool title=false);   // title: "[Order No. 1] Name" has its number apart
overlay::Note note(const std::vector<std::u16string>& rows);                  // no rows: not there
std::string key(const overlay::Note&);                                        // the same card has the same
}
