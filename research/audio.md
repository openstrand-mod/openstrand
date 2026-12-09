# Audio: the Wwise engine in ds.exe, Sam's voice path and mirroring sounds

Engineering reference for contributors who want to hear other players: where the game's sound engine is, how Sam's voice is
made and played, and how another game's sounds can be re-posted on a remote body. Status: **Research record**, 2026-12-10. Nothing
here is built in OpenStrand. Stranded Together built and ran it; this record keeps their findings and says which ones were
read again statically in the RE atlas for this build.

Target: Steam build 13300582. Addresses are RVAs (add `0x140000000` for the address in the process); Stranded Together writes
absolute addresses, the same minus `0x140000000` because it is the same build.

Source: the findings are from Stranded Together (TrollTaylor/stranded-together@937adbe): `docs/audio-research.md`,
`native/mod/partner_sound.cpp`, `native/mod/partner_voice.cpp` and the "Hey relay" section of `docs/coop-session.md`. Used with
the author's permission.

Tags: **[atlas]** read again statically for this record (code database, RTTI dump, export table, decompiled C of this
build). **[partner run]** measured by Stranded Together in live runs; not repeated here. **[partner data]** read from the game's
archives by their tools; this repository has no archive reader, so it is not checked here.

- [Summary](#summary)
- [The sound engine](#the-sound-engine)
- [Sam's voice](#sams-voice)
- [Playing a sentence on another body](#playing-a-sentence-on-another-body)
- [Mirroring other sounds](#mirroring-other-sounds)
- [The Hey call](#the-hey-call)
- [Open and not verified](#open-and-not-verified)

## Summary

| Finding | Status |
|---|---|
| ds.exe exports 345 names by their mangled C++ names, 199 of them `AK::SoundEngine` functions, so Wwise can be called with `GetProcAddress` and no signature scan | [atlas] |
| Every event post in game code ends in the by-id `PostEvent` (`0x3a1a5c0`); one detour on its caller `0x1dd2040` sees them all | [atlas] direct calls; [partner run] at run time |
| Sam's voice is one path: a message `MsgDSStartTalk`, handled by `DSTalkComponent` (`0x22d4f70`) | [atlas] code path; [partner run] that grunts and efforts take it too |
| A sentence is identified by GUID, so it is language independent; `TalkComponent_ExportedPlaySentence` replays it | [atlas] export and slot; [partner run] playback |
| Sam's resident sentences: 2,702 entries in 423 situations | [partner data] |
| Other sounds can be re-posted on a Wwise game object placed at the remote body's joints | [partner run], footsteps verified between two games |
| `SetSwitch` and `PostTrigger` are not called by game code | [atlas] static callers; [partner run] |

## The sound engine

- **Exports.** The export table of the executable (internal DLL name `NIP.Win64.Submission.DX12.Opt.Steam.exe`) has 345 names:
  199 `AK::SoundEngine`, 15 `AK::MemoryMgr`, 13 `AK::StreamMgr`, 4 `AK::MusicEngine`, 47 other `AK` names, five globals and 62 others
  [atlas]. The globals are `g_pRTPCMgr` `0x7e9b5c0`, `g_pSwitchMgr` `0x7e9b5e0`, `g_pRegistryMgr` `0x7e9b5f0`,
  `g_pAKPluginList` `0x7e9b7f8` and `g_pAssertHook` `0x4f565a0` [atlas]. The functions a remote-sound mod needs, with the first bytes
  checked against the executable [atlas]:

  | Export (`AK::SoundEngine::`) | RVA | First bytes |
  |---|---|---|
  | `PostEvent(AkUniqueID, AkGameObjectID, AkUInt32, AkCallbackFunc, void*, AkUInt32, AkExternalSourceInfo*, AkPlayingID)` | `0x3a1a5c0` | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 4C 89 74 24 20 41 57 48 83` |
  | `RegisterGameObj(AkGameObjectID)` | `0x3a1cf50` | `40 53 48 83 EC 20 48 8B D9 48 83 F9 E0 72 0B B8 1F 00 00 00` |
  | `UnregisterGameObj` | `0x3a21640` | `40 53 48 83 EC 20 48 8B D9 48 83 F9 E0 72 0B B8 02 00 00 00` |
  | `SetPosition(AkGameObjectID, const AkTransform&)` | `0x3a1fa50` | `48 83 F9 E0 72 06 B8 02 00 00 00 C3 E9` |
  | `SetRTPCValue(id, value, object, ms, curve, bypass)` | `0x3a1fc10` | `48 83 EC 48 0F B6 44 24 78 88 44 24 30 8B 44 24 70 89 44 24 28 44 89 4C` |
  | `ResetRTPCValue` | `0x3a1d5b0` | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83` |
  | `StopPlayingID(id, ms, curve)` | `0x3a20b20` | `85 C9 74 5C 48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 41 8B F8 8B F2` |
  | `StopAll(object)` | `0x3a20820` | `40 53 48 83 EC 20 48 8B D9 E8` |
  | `ExecuteActionOnEvent` | `0x3a17e30` | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 20` |
  | `SetGameObjectOutputBusVolume` | `0x3a1eef0` | `48 89 5C 24 08 57 48 83 EC 30 0F 29 74 24 20 48 8B DA 0F 57 F6 48 8B F9` |

  `PostEvent` has two more overloads by event name (`0x3a1a810`, `0x3a1a8f0`) with no direct callers in game code [atlas].
  The `cmp rcx,-0x20; jb` at the start of `RegisterGameObj`, `UnregisterGameObj` and `SetPosition` rejects game object ids from
  `0xFFFFFFFFFFFFFFE0` up [atlas]. The bank version (BKHD 135) and the `SetPosition` signature without a flags argument point
  to a Wwise 2019.2 era SDK; the structure layouts (`AkTransform`, `AkExternalSourceInfo`, `AkCallbackInfo`) must come from that
  SDK generation [partner data, inferred].
- **Start-up.** `0x1dd4280` calls `SoundEngine::Init` (`0x3a19380`), `RegisterGameObj` (`0x3a1cf50`) and
  `SetDefaultListeners` (`0x3a1ec30`) [atlas]; game object 0 is the listener and every other object uses the default listener, so
  an object a mod registers is heard without more setup [partner run for playback].
- **Game objects are Decima objects.** `0x1dc13f0` (`GraphSoundInstance::vfunc_39`; `0x1dc1570`, `SoundInstance::vfunc_39`, is its
  twin) registers the object's address as the id, then calls `SetPosition` with the doubles at object `+0x20/+0x28/+0x30` and the
  front and top vectors at `+0x44..+0x4c` and `+0x50..+0x58`. Decima is Z up and Wwise is Y up: the call sends `(x, z, y)` for
  the position and swaps the same two components of the two vectors. A mod's own game object must do the same swap [atlas,
  decompiled C].
- **Every post goes through one function.** The by-id `PostEvent` has 8 direct callers; one of them, `0x1dd2040` (call at
  `0x1dd21cb`), is called by the two sound-graph exports (`0x1dd1fb0` and `0x1dd0bb0`; Stranded Together names them
  `GraphSoundInterface::sPostEventExport` and `sExtPostEventExport`) and by `0x1dbe900` and `0x1dd3320`, and it also calls
  `StopPlayingID` (at `0x1dd227a`; the only other caller of `StopPlayingID` is `0x1dd3fd0`) [atlas]. The other seven
  `PostEvent` callers are fixed posts on game object 0 or `~0` (pause, resume, start-up events) [partner run]. At run time about 95 % of the posts came from `0x1dd2040`, on one sound thread, and voice posts came from job
  threads [partner run].
- **Not used by the game.** `SetSwitch` has only its two by-name overloads as callers (`0x3a20360`, `0x3a203d0`, tail jumps) and
  `PostTrigger` has no caller [atlas]; a mirror needs events and RTPC values only [partner run].
- **Sound resources.** Effects are graph sound resources; each runs a small program whose input is `inWwiseGameObjectID` and which
  posts ids taken from the generated Wwise id table (6,843 ids, no names) [partner data]. `SoundManager` is the global
  `0x7ae8700`; `0x1db61a0(SoundManager, 0, SoundResource*, flags)` creates a sound instance for the talk handler and for
  `SoundComponent` play (`0x235a460`) [atlas].

## Sam's voice

- **Data.** `DSPlayerEntityResource.ResidentSentenceGroupResource` (`+0x6b8`) points at a `DSSituationSentenceGroupResource`
  (`SituationResources` `+0x20`, `SituationIndex` hash map `+0x30`) of `DSSentenceSituationResource` (`ConditionalSentenceResources`
  `+0x20`, `SituationStringHash` `+0x30`); each entry is a `DSPlayerSentenceResource` (`SentenceResource` `+0x20`, `NoSpeakFlag`
  `+0x28`, `EchoSentenceIndex` `+0x30`, `IsNeedWaterVoice`, `IsTiredVoice`, `IsLongSentence` `+0x34..+0x36`); a `SentenceResource`
  has `Delivery`, `ShowSubtitles`, `SimpleSound`, `Animation`, `Text` and `Voice` [atlas, RTTI layouts]. The resident group has
  423 situations and 2,702 sentence entries over 1,566 distinct sentences (2,019 in Sam's sentence file: 924 spoken, 1,054
  non-verbal such as efforts and breaths) [partner data]. A situation is identified by a hash: CRC32C with start value 0, no final
  xor, the top bit cleared (`btr eax,0x1f`), made by `0x190d040` and used by the `PlayPlayerVoice` script export [atlas]; 52 of
  the 423 hashes resolve to names found in the executable (`Jumping`, `OutOfBreath`, `Snore`, `Humming`, `ReceivedLike`, ...)
  [partner data].
- **Code asks for a situation.** `DSPlayerSystem_sExportedPlayVoice` (`0x26e6e50`, name `PlayPlayerVoice`) goes to `0x26e98a0`,
  which hashes the name (`0x190d040`), builds `{hash, index -1, ...}`, checks it (`0x2717f30`) and calls `0x27352e0`:
  `add rcx,0x4500; jmp 0x26a6330`. `player + 0x4500` is the voice manager; `0x26a6330` takes its lock (`+0x1c8`) and calls the
  enqueue `0x26a6570`. `0x26a63c0` is a second wrapper with extra parameters, reached the same way from `0x2735300`
  (`add rcx,0x4500; jmp 0x26a63c0`) [atlas]. `0x26a6330` has 8 direct callers including the thunk and `0x26a63c0` has 19 including its thunk and one more tail jump [atlas];
  the thunk `0x27352e0` has 46 in game code (damage, cargo, carts, ropes, hunters) [partner data, count not repeated].
- **Animation events marked as voice.** `DSCustomSoundComponent::OnMsgAnimationSoundEvent` (`0x2d98d60` jumps to `0x2d83630`)
  turns events whose range is marked `IsVoice` (Sam: event indices 2500-2584) into `MsgDSVoiceTriggerEvent` (`+0x10`
  `SoundEventIndex`, size `0x18`) sent to the entity; only the node graph `sd_state_machine_setup_sam` handles it, and it calls
  `PlayPlayerVoice` again, so grunts and efforts end in the same queue [atlas for the component and the message type; partner run
  for the graph]. Footsteps are indices 3100-3199 [partner data].
- **Playback.** The voice manager's per-frame update `0x26c2040` (called from the player update `0x2730b30`) picks a sentence with
  `0x29232f0` (called only from `0x26c2040`), builds a `MsgDSStartTalk` (type size `0x48`, vtable `0x3cf3a50`; helper string
  `JNT_C_B_008_Head`), adds the sentence with `0x22d3d90(msg, SentenceResource*, delay, 0.1)` and sends it to the player entity with
  `0x235c990` [atlas for the calls].
- **The handler.** `DSTalkComponent::OnMsgDSStartTalk` is `0x22d4f70`; the handler table entry at `0x4ae8568` points at the thunk
  `0x22d6aa0`, a single `jmp 0x22d4f70`; the component's owner entity is at `component + 0x48` [atlas]. It reads the message's `+0x10`
  (a float, 1.5 in every message seen), `+0x28`, an array at `+0x38` with its count at `+0x30` and a stride of `0x18` bytes (entry
  `+0x00` the `SentenceResource*`, `+0x08` an optional `SoundResource*`), creates an instance with `0x1db61a0` for each entry that has a
  sound, and skips a message whose byte at `+0x40` is already set and sets it when done [atlas, decompiled C]. The sound pointer was null in all 83 messages measured; the
  sentence plays through its own external source. The handler runs on job threads [partner run]. The cargo menu's Sam, the BB and
  the cuff device have their own `DSTalkComponent`, so a filter must compare the owner entity with the local player entity
  [partner run].
- **Muting or replacing Sam.** A detour on `0x22d4f70` that compares the owner and drops the message mutes all of Sam's voice on
  that game, grunts included, and leaves footsteps, foley, cargo and weapons alone. Setting the talk volume to 0 does not hold: the
  game's own sound-instance update resets it one update later, so the working form stops the posted voice right after the post
  [partner run]. The bytes at `0x22d4f70` start `40 55 53 41 55 48 8D 6C 24 B9 48 81 EC F0 00 00` [atlas].

## Playing a sentence on another body

- `TalkComponent_ExportedPlaySentence` (`0x1df4f00`) is `mov rax,[rcx]; jmp [rax+0x68]`. `DSTalkComponent`'s vtable is `0x3cf65e0`;
  slot 13 (`+0x68`) is `DSTalkComponent::PlaySentence` at `0x22d3fe0` (first bytes `48 89 5C 24 18 55 56 57 48 81 EC B0 00 00 00 48`)
  [atlas]. Its signature is `(component, SentenceResource*, int, Params*)` [partner run]. The player's own voice never calls it
  (0 calls in the partner's runs), so a mod that calls it plays a line the game did not queue [partner run].
- A line is played by sentence GUID, resolved in the receiving game's own resource tables, so it does not depend on the voice
  language. The receiver plays it with `PlaySentence` on a talk component that follows the remote body's head, with the same gates
  as any partner line (paused, a menu, a cutscene, loading, further than 100 m) [partner run].
- A character with no grunts of her own can borrow another's sentence: Fragile has 79 playable lines (22 on-actor terminal lines
  and 57 radio lines), none of them efforts [partner data].

## Mirroring other sounds

- **Sender.** Detour the by-id `PostEvent` or its caller `0x1dd2040`, keep the posts whose Wwise game object belongs to the local
  player's components, and send `{event id, emitter slot, offset}`; RTPC values go with them (`SetRTPCValue`). Footsteps are
  taken by a position rule because the material emitters are not player components. Posts that must never be mirrored: the voice
  presets (the voice is sent as a sentence), the camera's events, the fixed posts on game object 0, and the player-mix states
  [partner run]. Which Wwise object ids are the local player's is known for the component-played sounds (the `SoundComponent` play
  paths `0x235a460`, `0x235aac0`, `0x23493e0`) and for the material emitter start `0x1ab3ca0` [atlas for the functions; partner run
  for the ownership rule].
- **Receiver.** Register an own Wwise game object, `SetPosition` it at the remote body's matching joint with the `(x, z, y)` swap,
  and `PostEvent` the same id on it; stop it with `StopPlayingID`. Only an allow-list of event ids is posted, learned from the ids
  the local game posted on its own player objects, so a sender cannot make the receiver post an arbitrary event. Every post played
  (playing id not 0) and ended with an end-of-event callback in the partner's runs; footsteps were verified between two games
  [partner run]. Looping sounds (vehicle engines, road noise) are re-sent while they play and stopped when the refreshes stop
  [partner run].

## The Hey call

Sam's shout is a queued situation. The on-foot handler `0x28c51f0` (input function `kDSFunctionCommon_Shout`) cycles a table of
four shout situations and enqueues one with `call 0x27352e0` at `0x28c54c8` (return address `0x28c54cd`); the zipline handler
`0x285b750` enqueues situation `0x50e4b74e` with `call 0x2735300` at `0x285bed2` (return address `0x285bed7`) [atlas for the call
sites and return addresses]. A detour on `0x26a6330` that accepts only the call returning to `0x28c54cd`, and one on `0x26a63c0` for
`0x285bed7`, sees exactly the shouts the game queued, on the local Sam. The other game then plays one of that situation's
sentences from its own resident group through `PlaySentence` on a talk component at the remote body's head. In the partner's runs the on-foot call was situation
`0x62f7ebfd` (entry 0 of its table) [partner run].

## Open and not verified

- Counts of sentences and situations, the 46 callers of the enqueue thunk, the 52 resolved situation names and the voice-line
  inventory are archive facts [partner data]; no reader here checks them.
- `MsgDSStartTalk` has no members in the RTTI dump; its field layout is from the handler's decompiled C and the partner's logs.
- Nothing in this record was run in an OpenStrand build: the volume behaviour, the allow-list, the call-site return-address
  filters and playback are [partner run] only.
- Whether a sound mirror is worth its cost (hooking the main post path of a shipping game in every player's process) is a product
  decision, not a research one.
