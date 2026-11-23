#pragma once
// The job board in the game (docs/reference/features/jobs.md, "The job board"; config `jobs`, key `job_board_key` or
// F7's Job board): a telop page of the jobs a player can start. Two lists: the server's community jobs (the answer to
// `puppet.job list`) and the story catalogue (jobs.h storyCatalogue: the verified entries, and the others with why
// not), filtered by mode (all, convoy, race). A row's actions load it (`fetch ID MODE`, `story ENTRY MODE`), start it
// (`go`), show its board (`board ID DIGEST`) or like it (`like ID`). Every action is one `puppet.job` line through the
// command path, as the debug menu's and Strandbox's rows are, so a test driver writes the same lines.
// Keys (the debug menu's): Up/Down choose, Left/Right switch the list, PgUp/PgDn the mode filter, Enter opens a row's
// actions or runs one, Esc goes back (and closes). Pure: no game, no server, no clock but the caller's.
#include "jobclient.h"
#include "jobs.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::jobboard {
constexpr size_t RowsShown=8,LogShown=3,LogKept=16,ScoresShown=5;
enum class Source : uint8_t { Community, Story };
enum class Filter : uint8_t { All, Convoy, Race };
const char* sourceName(Source);
const char* filterName(Filter);
struct Row {
    Source source=Source::Community;
    std::string id,name,digest,tier,why;   // why: a row that cannot be loaded here, and why not ("" when it can)
    bool convoy=true,race=true;unsigned version=0;int64_t runs=0,likes=0;
};
struct Choice { std::string name,line; };  // one of a row's actions: its name and its puppet.job line ("": not offered)
enum class Key : uint8_t { Up, Down, Left, Right, Enter, Back, PageUp, PageDown };
Row rowOf(const jobclient::Listed&);
Row rowOf(const jobs::StoryEntry&);
std::vector<Choice> choices(const Row&);
class Board {
public:
    // post: the shared command path ("VERB ARGS" for puppet.job; the caller adds the stamp); false: refused.
    explicit Board(std::function<bool(const std::string&)> post={});
    // Shown, with the community list asked again when the server can be read (job_token and online_server).
    void open(bool server);
    void close(){shown_=false;level_=0;}
    bool shown() const {return shown_;}
    void community(const std::vector<jobclient::Listed>&);   // the server's list
    void story(const std::vector<jobs::StoryEntry>&);         // the catalogue (the family entry "order-*" is not a row)
    void scores(const std::string& id,const std::vector<std::string>& lines);   // a job's board, from the server
    void note(const std::string&);
    void key(Key);
    Source source() const {return source_;}
    Filter filter() const {return filter_;}
    unsigned level() const {return level_;}            // 0 the list, 1 a row's actions
    size_t row() const {return row_;}
    std::vector<Row> visible() const;                   // the list shown, filtered
    std::optional<Row> selected() const;
    std::string title() const;
    std::string body() const;
    const std::deque<std::string>& log() const {return log_;}
    unsigned posts() const {return posts_;}
    unsigned refused() const {return refused_;}
    size_t communityRows() const {return community_.size();}
    size_t storyRows() const {return story_.size();}
    bool server() const {return server_;}
private:
    void send(const std::string& line,const std::string& what);
    std::function<bool(const std::string&)> post_;
    std::vector<Row> community_,story_;bool shown_=false,server_=false,listed_=false;
    Source source_=Source::Community;Filter filter_=Filter::All;unsigned level_=0;size_t row_=0,choice_=0;
    std::string scoresFor_;std::vector<std::string> scores_;std::deque<std::string> log_;unsigned posts_=0,refused_=0;
};
}
