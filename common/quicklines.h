#pragma once
// The eight ready lines of the quick chat (../mod/quickchat.h). The server knows them too: with the rule chat=quick they are all it takes, so strangers
// can talk where nobody reads along. Each player reads them in his own language (tongue.h).
#include <string>
namespace quicklines {
constexpr size_t Count=8;
inline constexpr const char* Lines[Count]={"Ready","Wait for me","Over here","Come look at this","Thanks","Need cargo help","BTs here","Going to the next knot"};
inline bool has(const std::string& text){for(auto l:Lines)if(text==l)return true;return false;}
}
