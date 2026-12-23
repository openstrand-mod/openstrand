#pragma once
// What the launcher and the drawing over the game say, in the player's language (docs/contributing/translating.md). The code speaks English; one
// table per language (lang/CODE.tsv, in the program itself) turns a finished English line into another. A line not in the table stays English.
// A table line is "English TAB translation". {1}, {2} stand for whatever is there (itself said in the language when the table has it), {#1} only
// for a number, a time or a distance. Lines of several sentences, or of parts with commas, are taken apart when every part is known.
#include <memory>
#include <set>
#include <string>
#include <vector>
namespace common::tongue {
struct Language { std::string code,own; };                     // "zh-Hans", its name in itself
const std::vector<Language>& languages();                      // those in this program, English first
std::string closest(const std::string& locale);                // of a Windows locale name ("zh-CN", "de-AT"): the language here, "en" when there is none
class Table {
    struct Part { std::string text;int hole=0;bool number=false; };   // hole: 0 none, else which one follows the text
    struct Pattern { std::vector<Part> from,to;size_t weight=0; };
public:
    explicit Table(const std::string& tsv,std::string* why=nullptr);   // why: the first line that is not in the form, "" when all are
    std::string say(const std::string& english) const;         // the line itself when it is not known
    size_t lines() const {return lines_;}
    const std::string& own() const {return own_;}
    struct Hidden;Hidden& hidden() const {return *h_;}
private:
    bool find(const std::string&,std::string& out,int depth) const;
    bool split(const std::string&,std::string& out,int depth) const;
    static std::vector<Part> parts(const std::string&,bool& good);
    std::shared_ptr<Hidden> h_;size_t lines_=0;std::string own_,join_=" ",comma_=", ",stop_=".";
};
// ---- The one in use, for the whole program
bool use(const std::string& code,const std::string& more="");  // "en": none. more: a translator's own table on top of it. false: no such language
std::string code();
std::string say(const std::string& english);
bool foreign();                                                // another language than English is in use
std::set<std::string> misses();                                // what was asked for and not known, for the tools
constexpr unsigned Han=1,Kana=2,Hangul=4;
unsigned scripts(const std::string& utf8);                     // which of these a line has: the usual Latin fonts do not draw them
unsigned scriptsOf(const std::string& code);                   // and which a language needs
}
