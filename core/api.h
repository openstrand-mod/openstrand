#pragma once
// The strand server's HTTP API as both sides name it: the paths the launcher, the mod and a linked server call and the
// server routes (../world/front.cpp, ../world/api.cpp), and the field names more than one tree reads or writes. A path
// typed twice is a 404 at run time when one side changes; a path named here is a compile error.
// The paths are relative to the server's base (the secret prefix, if any: launcher strand::base, mod serverBase).
namespace api {
// The call's name as the server's API routes it: the path without "/coop/".
constexpr const char* callOf(const char* path){return path+6;}
constexpr const char* Coop="/coop/";
// The game's own world (the mod and the dashboard read these with a notice or dashboard token)
constexpr const char* Notices="/coop/notices",*Colours="/coop/colours",*Chat="/coop/chat",*Report="/coop/report",*Stats="/coop/stats",
    *Rankings="/coop/rankings",*Travel="/coop/travel",*Map="/coop/map",*Pins="/coop/pins",*WorldIds="/coop/world-ids",
    *Board="/coop/board",*Events="/coop/events",*Footpaths="/coop/footpaths",*Cases="/coop/cases",*Journal="/coop/journal",*Handover="/coop/handover",
    *Lost="/coop/lost",*Vehicles="/coop/vehicles",*Together="/coop/together",*Built="/coop/built",*Signs="/coop/signs";
// The launcher's API (world/api.h)
constexpr const char* Policy="/coop/policy",*Me="/coop/me",*Mine="/coop/mine",*Friends="/coop/friends",
    *Choices="/coop/choices",*Offer="/coop/offer",*Ticket="/coop/ticket",*NoticeToken="/coop/notice-token",
    *RelayToken="/coop/relay-token",*DashboardToken="/coop/dashboard-token",*Dashboard="/coop/dashboard",
    *Collection="/coop/collection",*Import="/coop/import",*StoryState="/coop/story-state",*StorySave="/coop/story-save",*GroupStory="/coop/group-story",
    *Directory="/coop/directory";
// The owner's calls (signed with the owner key): Owner + the call
constexpr const char* Owner="/coop/owner/",*OwnerPlayers="/coop/owner/players",*OwnerReview="/coop/owner/review",
    *OwnerMember="/coop/owner/member",*OwnerRemovePlayer="/coop/owner/remove-player",*OwnerPolicy="/coop/owner/policy",*OwnerReports="/coop/owner/reports",
    *OwnerStorySave="/coop/owner/story-save",*OwnerGroupStory="/coop/owner/group-story";
// Jobs and route challenges (world/jobs.h, world/challenges.h)
constexpr const char* Jobs="/coop/jobs",*Job="/coop/job",*JobBoard="/coop/job-board",*JobBest="/coop/job-best",*JobToken="/coop/job-token",
    *JobPublish="/coop/job-publish",*JobTrial="/coop/job-trial",*JobBuild="/coop/job-build",*JobLike="/coop/job-like",*JobRemove="/coop/job-remove",*JobRunStart="/coop/job-run-start",
    *JobRunEvent="/coop/job-run-event",*JobEvent="/coop/job-event",*JobFaction="/coop/job-faction",*JobCrew="/coop/job-crew",*Places="/coop/places",*Place="/coop/place",*PlacePut="/coop/place-put",*PlaceRemove="/coop/place-remove",*PlaceCrew="/coop/place-crew",*Favour="/coop/favour",*Walks="/coop/walks",*WalkPut="/coop/walk-put",*JobRunResult="/coop/job-run-result",*Challenges="/coop/challenges",
    *ChallengePublish="/coop/challenge-publish",*ChallengeResult="/coop/challenge-result";
// Between linked servers (world/link.h) and the game's gateway
constexpr const char* LinkPull="/link/pull",*LinkEvents="/link/events",*GateVersion="/gate/e/getVersion";
// Headers a token travels in (the server finds them by their lower-case names)
constexpr const char* TokenHeader="X-Coop-Token",*JobTokenHeader="X-Coop-Job-Token";
// Field names both sides use
constexpr const char* WaitMs="wait_ms",*RelayId="relay_id",*Since="since";
}
