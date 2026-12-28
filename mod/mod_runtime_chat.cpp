// The chat on the overlay (chatfeed.h): the lines of the others and what he types himself. tickChat (mod_runtime_events.cpp) reads, sends and takes the keys; where
// the overlay cannot draw, the lines come in the game's message log and what is typed on its caption, as before.
#include "runtime.h"
#include "chatfeed.h"
#include "hudcover.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {constexpr uint64_t DrawsMs=4000;}                                                 // with something to show and nothing drawn for so long, the overlay does not come
bool Runtime::chatOnCard() const {return config.overlay&&!chatCardFailed&&!flyEditing&&!hudCoverWanted.load()&&mod::overlay::trouble().empty();}   // (from the air, and wherever the game's display is covered, its news are drawn already)
bool Runtime::chatFresh(){return std::exchange(chatDirty,false);}
// A line of another player; false: it is for the game's message log.
bool Runtime::chatHeard(const mod::colours::Text& line){
    if(!line.nameUnits||!chatOnCard())return false;
    const auto body=line.text.size()>line.nameUnits+2?line.text.substr(line.nameUnits+2):std::u16string();
    chatFeed.add(mod::hudcover::plain(line.text.substr(0,line.nameUnits)),mod::hudcover::plain(body),config.playerColours&&line.rgb?mod::overlay::ofRgb(line.rgb):0xffffe08bu);
    chatDirty=true;return true;}
// What is typed: on the card, or on the game's caption.
bool Runtime::chatTyped(const std::u16string& title,const std::u16string& text){
    chatDirty=true;
    if(chatOnCard()){chatOnCaption=false;return true;}
    chatOnCaption=true;mod::help::Place place;place.y=700;
    if(text.size()<=1)return chatHud->show(std::u16string(),title,place);   // nothing typed yet: the small title fades and only a dash stays (live gs104), while every key goes here
    return chatHud->show(title,text,place);}
void Runtime::chatTypedAway(){chatDirty=true;if(std::exchange(chatOnCaption,false))chatHud->hide();}
void Runtime::chatPaint(mod::overlay::Scene& scene,std::string& key,uint64_t now){
    if(!chatBox||!chatOnCard()){chatDrawFrom=0;return;}
    const double at=mod::overlay::clock();const bool typing=chatBox->typing();
    const bool room=(inWorldNow()||terminalNow)&&!pauseOnlyNow&&!photoModeNow&&!talkView()&&!filmOn()&&!tourAt&&!scene.menu.open&&!scene.catalogue.open&&!scene.speech.on;
    if(!room||(!typing&&!chatFeed.any(at))){chatDrawFrom=0;return;}
    const bool draws=mod::overlay::drawing();
    if(draws)chatDrawFrom=0;else if(!chatDrawFrom)chatDrawFrom=now;
    else if(now>=chatDrawFrom+DrawsMs){
        chatCardFailed=true;note("CHAT the overlay does not draw: the game's message log has the lines\n");
        for(auto& l:chatFeed.unseen()){const auto name=mod::nametag::fromUtf8(l.name);chatLines.emplace_back(name+u": "+mod::nametag::fromUtf8(l.text),0,name.size());}
        return;}
    chatFeed.look(draws,at);
    const auto& line=chatBox->line();size_t used=0;for(char16_t u:line.text())used+=u<0xdc00||u>0xdfff;
    scene.chat=chatFeed.picture(typing,line.whole(),mod::chat::MaxChars-std::min(used,mod::chat::MaxChars),at);
    scene.play=true;key+=(key.empty()?"chat|":"+chat|")+std::to_string(scene.chat.lines.size())+"|"+(scene.chat.lines.empty()?std::string():std::to_string(scene.chat.lines.back().at))+(typing?"|"+scene.chat.text+"_":std::string());}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
