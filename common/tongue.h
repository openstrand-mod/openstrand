#pragma once
// What the launcher and the drawing over the game say, in the player's language (docs/contributing/translating.md). The code speaks English; one
// table per language (lang/CODE.tsv, in the program itself) turns a finished English line into another. A line not in the table stays English.
// A table line is "English TAB translation". {1}, {2} stand for whatever is there (itself said in the language when the table has it), {#1} only
// for a number, a time or a distance, {*1} for a name, which stays as it is. Lines of several sentences, or of parts with commas, are taken apart when every part is known.
// What players call their jobs and things is theirs: "Hold the hill" is no order to hold "the hill". So a name (Said::Name), and what stands
// in a place of a line, is only translated as a whole line, with numbers in it, or by a pattern of more than one word.
#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>
namespace common::tongue {
struct Language { std::string code,own; };                     // "zh-Hans", its name in itself
const std::vector<Language>& languages();                      // those in this program, English first
std::string ofGame(unsigned eLanguage);                        // of the game's own number for a language (ELanguage): ours for it, "en" when there is none, "" for no such number
std::string closest(const std::string& locale);                // of a Windows locale name ("zh-CN", "de-AT"): the language here, "en" when there is none
enum class Said : uint8_t { Line,Name };
class Table {
    struct Part { std::string text;int hole=0;bool number=false,name=false; };   // hole: 0 none, else which one follows the text
    struct Pattern { std::vector<Part> from,to;std::array<bool,10> names{};size_t weight=0;bool loose=false,weak=false; };   // loose: one word and then anything ("Hold {1}"); weak: hardly a word between two places ("{1} and {2}")
public:
    explicit Table(const std::string& tsv,std::string* why=nullptr);   // why: the first line that is not in the form, "" when all are
    std::string say(const std::string& english,Said as=Said::Line) const;   // the line itself when it is not known
    size_t lines() const {return lines_;}
    const std::string& own() const {return own_;}
    struct Hidden;Hidden& hidden() const {return *h_;}
private:
    bool find(const std::string&,std::string& out,int depth,Said,bool whole=false) const;   // whole: not taken apart at its sentences
    bool split(const std::string&,std::string& out,int depth,Said,bool sentences) const;
    static std::vector<Part> parts(const std::string&,bool& good);
    std::shared_ptr<Hidden> h_;size_t lines_=0;std::string own_,join_=" ",comma_=", ",stop_=".";
};
// ---- The one in use, for the whole program
bool use(const std::string& code,const std::string& more="");  // "en": none. more: a translator's own table on top of it. false: no such language
std::string code();
std::string say(const std::string& english,Said as=Said::Line);
// A line of cells, two spaces or more between them ("P  Text chat"): the line where a table has it, else each cell on its own; the last step once, for all of it.
std::string sayCells(const std::string& english,Said as=Said::Line);
// What every finished text goes through last, foreign or not (ownkeys.h: the keys as the player chose them); nullptr: nothing.
using Finish=std::string(*)(const std::string& english,std::string said);
void finish(Finish);
bool finishes();
bool foreign();                                                // texts have to go through say(): another language than English is in use, or something finishes them
std::set<std::string> misses();                                // what was asked for and not known, for the tools
constexpr unsigned Han=1,Kana=2,Hangul=4;
unsigned scripts(const std::string& utf8);                     // which of these a line has: the usual Latin fonts do not draw them
unsigned scriptsOf(const std::string& code);                   // and which a language needs
}
