#include "settings.h"
#include <fstream>
#include <iterator>
namespace launcher::settings {
bool lineSafe(const std::string& name,const std::string& game){
    return name.find_first_of("\r\n")==std::string::npos&&game.find_first_of("\r\n")==std::string::npos;
}
Pairs pairs(const Values& v,const std::string& name,const std::string& game){
    return {{"name",name},{"game",game},{"choice",std::to_string(v.choice)},{"port",std::to_string(v.port)},
        {"others_drawn",std::to_string(v.othersDrawn)},{"group_secret",std::to_string(v.groupSecret)},{"player_id",std::to_string(v.playerNumber)},{"group_policy",v.groupPolicy},{"build_received",std::to_string(v.buildReceived)},{"quick_chat",std::to_string(v.quickChat)},{"challenge",v.challenge},{"online_save",v.onlineSave},{"play_as",v.playAs},{"publish_jobs",std::to_string(v.publishJobs)},{"port_mapping",std::to_string(v.portMapping)},{"steam_join",std::to_string(v.steamJoin)},{"show_all_settings",std::to_string(v.showAll)},{"style_for_all",std::to_string(v.styleForAll)},{"style_was_set",std::to_string(v.styleWasSet)},{"normal_told",v.normalTold?"1":"0"},{"guide_seen",v.guideSeen?"1":"0"},{"game_service",v.gameService?"1":"0"},{"service_told",v.serviceTold?"1":"0"},{"news_seen",v.newsSeen},{"language",v.language},{"crash_seen_ms",std::to_string(v.crashSeenMs)}};
}
Saved save(const std::filesystem::path& file,const Values& v,const std::string& name,const std::string& game,Pairs more){
    Saved out;
#ifndef MUTANT_SETTINGS_LINEBREAK
    if(!lineSafe(name,game)){out.note="settings not saved: the name or the game folder holds a line break";return out;}
#endif
    auto all=pairs(v,name,game);
    for(auto& kv:more)all.push_back(std::move(kv));
    try{atomicWrite(file,settingsText(readSettingsFile(file),all));out.ok=true;}
    catch(const std::exception& e){out.note=std::string("settings not saved: ")+e.what();}
    return out;
}
std::string read(const std::filesystem::path& file){
    try{std::ifstream f(file,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
    catch(const std::exception&){return {};}   // a reader falls back to its defaults
}
}
