// The launcher's own settings in launcher.ini, without a window: the values the Settings pages and the Play page keep, the
// pairs written to the [launcher] section, and a save that never drops the other sections (the choices kept per
// server, the job queue). main.cpp holds one Values object for them and writes it through save().
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include "core.h"
namespace launcher::settings {
using Pairs=std::vector<std::pair<std::string,std::string>>;
// The scalar settings of the [launcher] section. (Those with a type of their own, the host, voice, update, directory and
// group choices, bring their own pairs to save().)
struct Values {
    int choice=0;                          // Host, Join, Play solo, Play online, the normal game
    unsigned port=49000;
    unsigned othersDrawn=GroupOthers;
    uint32_t groupSecret=0;                // the key of the group this player hosts
    uint64_t playerNumber=0;               // this player's number on a group's relay
    std::string groupPolicy="friends";
    std::string challenge;
    std::string onlineSave,playAs;         // Play online: which save, "" not chosen yet, and what for (onlinesave.h)
    std::string language;                  // of the launcher and the drawing over the game (../common/tongue.h), "" the one of Windows
    long long crashSeenMs=0;               // the newest game crash the player was told about (UTC ms; crashcard.h)
    bool buildReceived=true,quickChat=true,publishJobs=false,portMapping=false,steamJoin=true,showAll=false,styleForAll=true,styleWasSet=false,normalTold=false,guideSeen=false,gameService=false,serviceTold=false;std::string newsSeen;   // normalTold: the normal game was explained once; newsSeen: the version whose news he was told (whatsnew.h)
};
// The pairs for the keys of Values, with the player's name and the game folder (UTF-8), in the order of the file.
Pairs pairs(const Values&,const std::string& name,const std::string& game);
// The name or the game folder holds a line break: written as it is it would split the line and break the file.
bool lineSafe(const std::string& name,const std::string& game);
struct Saved {bool ok=false;std::string note;};   // note: why nothing was written (a line for the log), "" on success
// launcher.ini with the [launcher] section set to pairs(...) followed by `more`, every other section as it was. An
// unreadable file or a name with a line break writes nothing.
Saved save(const std::filesystem::path& file,const Values&,const std::string& name,const std::string& game,Pairs more);
// The file for a reader: "" when it is missing or cannot be read (a reader falls back to its defaults; a writer uses readSettingsFile).
std::string read(const std::filesystem::path& file);
}
