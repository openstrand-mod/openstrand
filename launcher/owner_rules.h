#pragma once
// The server's rules in words for its owner (the "Server owner" window): a readable name, a group, what the rule does, what
// each allowed value means and the range of a number, keyed by the rule's name. Portable: no window, no network. The server
// sends every rule's key, value, preset value and a sentence for the current value (strand::Setting); this table adds the
// rest, and owner_rules_test.cpp fails when a rule of the server's policy code (world/world.cpp setPolicy) has no entry here or
// the entry's values or range differ from the server's. A rule this table does not know (a newer server) is still listed and
// edited as text.
#include <string>
#include <vector>

namespace launcher::ownerrules {
enum class Kind {Choice,Number,Text};
enum class Group {Joining,Building,Story,Chat,Cleanup,Other};
struct Choice {const char* value;const char* means;};
struct Rule {
    const char* key;     // the server's name for the rule ("accept_offers")
    const char* name;    // what the owner calls it
    Group group;
    const char* what;    // what it does, in a sentence or two
    Kind kind;
    std::vector<Choice> choices;   // Choice: every allowed value with its meaning
    long long least,most;          // Number: the allowed range
    const char* unit;              // Number: "objects", "seconds", "" ...
    const char* zero;              // Number: what 0 (or the least value) means, "" when nothing special
    const char* warning;           // "" none: a caution the owner must read before turning it on
};
const std::vector<Rule>& all();
const Rule* find(const std::string& key);
const char* groupName(Group);
// The headings in the order the rules are listed under them.
const std::vector<Group>& groups();
// A value in words for the rules list: "invite: by invitation only", "4000 objects", "0: no limit". Unknown rule or value: the value.
std::string valueWords(const std::string& key,const std::string& value);
// A value in words for a column: a choice as its meaning alone ("by invitation: whoever has the group's key"), a number with its unit.
std::string valueShort(const std::string& key,const std::string& value);
// The explanation shown when a rule is selected: what it does, its current value (the server's own sentence when it gave one),
// every allowed value with its meaning, the preset's value, the warning. `preset` is the preset's name and `presetValue` its value.
std::string details(const std::string& key,const std::string& value,const std::string& serverSentence,const std::string& preset,const std::string& presetValue);
// What the field for a number says about its range: "0 to 4000 objects".
std::string rangeText(const Rule&);
// One sentence for each preset ("friends", "solo", "public"), shown before it replaces the rules.
const char* presetSentence(const std::string& preset);
// Whether `value` is allowed for the rule (a number in range, a listed choice); true for a rule this table does not know.
bool allowed(const std::string& key,const std::string& value);
}
