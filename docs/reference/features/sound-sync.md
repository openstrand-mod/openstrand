# Sound and voice from other players' bodies

How other players' footsteps, gear sounds and voice lines are heard from their drawn bodies. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Wire: [wire-protocol.md](../wire-protocol.md#sound-and-voice-sound).
Status: [STATUS.md](../../../STATUS.md).

Configuration: `others_sound`, `others_voice` (on by default), `others_sound_apply`, `others_voice_apply` (native writes, on in the launcher's group play).

Built and tested without a game. Nothing here has run in the game. Design from Stranded Together's sound and voice mirrors (`partner_sound.cpp`,
`partner_voice.cpp`, `self_voice.cpp`, same game build), rebuilt for many players and for a server that culls by distance.

## What travels

No audio crosses the wire. The receiver's own game plays its own banks. A `SOUND` payload (`soundrules.h`) carries items:

- an event item: the Wwise event id the game posted on our Sam, the joint slot it sounded nearest (head, feet, hands, back, hips), the offset from that
  joint in centimetres, an age, and up to four parameter values (RTPC) the game had set on that object;
- a voice item: the GUID of a Sam talk sentence (language independent), and an age.

At most 16 items and 772 bytes a payload, one payload per 100 ms; the decoder refuses a payload that has anything unknown, whole.

## Capture (our Sam)

Capture-only detours (`detour.h`, forwarding to the game first) on the game's Wwise `PostEvent`, `RegisterGameObj`, `UnregisterGameObj` and `SetRTPCValue`,
the three `SoundComponent` play paths (they only record who is registering an object) and the `MsgDSStartTalk` handler. Hooks copy a few words into a lock-free ring
and nothing else; the game thread's tick drains it. An event is sent when all of these hold:

1. **Ownership.** The object was registered inside one of our Sam's sound components' play paths (the component's owner chain reaches our Sam), or by no play path at all and
   the post lies within 1 m of their root or 0.5 m of a foot (the material emitters: footsteps). Camera, Odradek and talk components are never their foley; BB and gear sounds are held
   back (`Policy`) until a live run shows they can be told apart.
2. **Lists.** Not in the deny list (voice presets, the camera's, the fixed global posts, the Sam voice bus). An event posted on our Sam's own owned object is learned for the session
   (the receiver may then play it); a seed list from Stranded Together's runs is known from the start.
3. **Gates.** The game accepted the post (a playing id), and we are in play (not in a cutscene, a menu or loading).
4. **Rates.** The same event at the same joint within 30 ms is one sound; a token bucket of 40 items a second (burst 16) caps the sender; voice lines have their own bucket of 3 a second.

Breathing and grunts are voice lines (sentences), not events.

## Replay (their bodies)

Per source: a bucket of 32 items a second, a fair queue (24 items a source, 64 sources), at most 12 plays and 2 voice lines a tick. An item is refused when the player's body is not drawn, is farther than 100 m, the item is older than 1.5 s,
the event is not allowed here (seeded or learned) or the game is paused, in a cutscene or loading; everything the game accepted is stopped after 8 s, when its source leaves, or when a gate closes.
Events are posted on a pool of 24 Wwise game objects of this DLL, bound to (source, joint) and placed at the joint plus the offset (the offset clamped to 2 m). Voice lines are
resolved to the sentence in our own resident sentence group and played with `DSTalkComponent::PlaySentence` on the drawn body's talk component, never during a cutscene, the same line from the same player at most once in 300 ms.

A replay calls the original Wwise `PostEvent` through the detour's trampoline, so the capture hook does not see it. A second guard covers a post that does reach the hook
anyway (the fallback call path, another thread, or foreign code): `postOrigin()` treats a post as our replay when the posting thread is inside the replay scope or the game
object is in the placement pool. Such a post is never sent; it is counted in `capture.recaptured` and its event id in `capture.recaptured_events`. These two signals, and
`receive.played_events_by_source` (each accepted play attributed to the source that asked for it), are the occurrence-level provenance the live check uses instead of a bare
event-hash overlap. Two copies can post the same generic foley hash locally, so overlap alone does not identify an echo.

## Addresses

Verified in the RE atlas against the pinned build; the verdicts are in [mod/game_offsets.md](../../../mod/game_offsets.md#sound-and-voice-from-other-bodies-soundsync) with credit.
Every detour site and called function is pinned by its bytes (`codepins.h`) and installed all or none.

## Not done

- `EmitterStart` (the material emitter's registration) has a rip-relative operand in its first bytes and cannot use the plain trampoline; registrations outside the play paths are treated as emitter-like instead.
- A leaving player's pool objects are reclaimed by use, not at once (the server tells the module no event; their sounds stop after 8 s).
- Distance attenuation uses the game's own default for the pool object; no per-object settings.

## Live checks

Automated two-copy acceptance scenario: [soundsync_smoke.py](../../../tools/dskit/kit/soundsync_smoke.py) (`dskit smoke soundsync TAG`, loopback `openstrand-server`). It enables `others_sound_apply` on both copies and keeps `others_voice_apply` off (read-only voice census of the resident sentence group and `DSTalkComponent` presence, leaving unknown audio and sentence IDs unapproved). Game-thread counters and the voice census are read from `mod_status` (`sound`), proving one walking copy's capture, exact seeded event-ID mirroring on the stationary copy, zero self/peer echo, and distance cull + `StopPlayingID` beyond 100 m.
The check requires zero replay calls at the capture detour and attributes every accepted play to the requesting peer through `receive.played_events_by_source`. Both copies can independently post the same foley hash. The report records those overlaps in `reflected_events`.
Opt-in `SOUNDSYNC_VOICE_APPLY=1` adds a native voice replay stage: both copies install the talk detour and `PlaySentence`, the first copy holds the game's shout key (5) while the second stands still, and the stage proves a captured and sent talk, a received and planned voice item, a played sentence with zero refusals, no voice on the sender (no echo) and zero faults. The trigger is the game's own shout; an absent talk fails the stage rather than skipping it.

Manual / full checks with `others_sound_apply` and `others_voice_apply` true in `mod.json` on both games, two players within 20 m, then repeat with the second player beyond 100 m:

1. Start the game: the mod log has `SOUND installed`. A line `SOUND off: ... differs from the pinned build` names the pin that failed (a function another tool patched).
2. Walk, run, jump and pick up cargo on one player. The 30-second log line `SOUND sent N items` rises on them and `heard` on the other; the label counts name each owner the sender found
   (`DSCustomSoundComponent of the player`, `registered outside a play path`). Labels that are not Sam's (UI, music, radio) must not appear with sent items.
3. The watcher hears footsteps at the walker's feet and gear sounds at their back, not from themselves. If steps sound from the wrong place the joint order in `SlotJoint` is wrong (head 31, left foot 68, right foot 63,
   right hand 9, left hand 38, back 4, hips 1 on the 77-joint layout).
4. One player says a line (the game's own talk, e.g. at a facility): the other hears it from their head. `refused` rising with `sentence not in our resident group` means the GUID map misses it.
5. Pause either game, or start a cutscene: nothing new plays on the other side and what played stops.
6. With 10 players in one place the module log's rates stay under the caps and the frame time does not move.
