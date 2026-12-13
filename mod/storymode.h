#pragma once
// Whether this game plays one shared story with the group (not "each our own story", not the Own pace style, not a server that
// shares no story orders). A feature that makes the group's story one thing asks here: the cuff's order list (orderhide.h, the
// hide of one player is the hide of all) and the story cutscenes. A feature that is about being near each other does not.
//
// The facts, each from where it is known:
//   launcher  config `story_shared`: the launcher puts the player in the group's shared story when he hosts "Shared story", or when
//             he joins with the group's own save set and a start rule that takes the host's save; never in the Own pace style
//             (launcher/main.cpp prepareFinishContext, launcher/core.cpp). Absent in a hand-written config: not shared.
//   server    the server's rule `story_cases` (storycases.h Settings::sharing): `off` shares no story order, so nobody has one story.
// `share_story_cases` is no signal: the launcher writes it in every group.
namespace mod::storymode {
struct Facts {bool launcher=false,serverShares=true;};
inline bool shared(const Facts& f){
#ifdef MUTANT_STORYMODE_LAUNCHER
    return f.serverShares;
#elif defined(MUTANT_STORYMODE_SERVER)
    return f.launcher;
#else
    return f.launcher&&f.serverShares;
#endif
}
}
