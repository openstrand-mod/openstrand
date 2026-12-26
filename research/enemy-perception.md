# How an enemy perceives the porter: nine hypotheses and the lab instruments that test them

Build 13300582, static research 2026-11-29. Lab only (`mod/perception.h`, the `perc` lines). None of this has run live
yet; each hypothesis below names the check that decides it. Follows "Where a MULE holds the porter" in
`multi-sam-authority.md`.

## What the code says

- `AI+0x3988` is not an awareness record: the AI manager's job builder (`0x2556040`) writes `mgr+0xca7e8` into every
  AI each frame. Its `+0x70` is the first per-player record's `Player*` (`mgr+0xca858`, 8 records of `0x108`).
- `AI+0x28/+0x30` is a sorted dependency set rebuilt from the AI's own knowledge when `AI+0x20` is set (`0x2541c20`,
  `vt[+0x70]` = `0x22ecfd0`). It is an output, so writing it changes nothing.
- The DS visual sensor (`0x2e4f220`) walks the global stimulus list (`*(*(0x7be0d38)+0x3c398)`, next at `+0xc8`) and
  pushes every stimulus that passes the filter `0x2e5fa40` into a channel of `DSAINoticeAndKnowledge` `N = *(AI+0x3ad8)`.
  A stimulus counts as a player when its GameActorID (`stim+0x88`, low 21 bits) has type 0.
- `N.vt+0x38` (`0x2e8daf0`) turns the channels into notices. It loops over every entry of every channel except the
  player channel (id 1): there only `items[0]` becomes a PlayerVisual notice (`0x2e8dd50..0x2e8dda5`).
- Before each entry becomes a notice the game calls `N+0x560`, `bool filter(kind, entry, N, ctx)` (`call r10`; a null
  filter keeps the entry). MULE init installs `0x2aff430`.
- A spawned MULE also gets porter knowledge without perception (`DSMuleNoPerceptionKnowledgeComponent`, vtable
  `0x3db84e0`, update slot 5 = `0x2ae7c30`), fed from the local player's status block.
- `AIManager_sExportedCreateVisualStimulus` (`0x25633f0`) refuses a resource whose `Duration` is -1. The component's
  own stimulus (`AIVisualStimulusComponent` post-update `0x242f340`) lasts for ever and is removed by `0x254ce00`. A
  stimulus made by the export with a finite Duration expires by itself.

## Every way a notice gets into the store

Emptying the player channel does not keep a MULE from knowing where the porter is. Seen live with the channel empty: a camp in alarm whose
MULEs all held `0x55` PlayerLastKnown, `0x54` CPOrder, `0x5a` and `0x5d` InCombat with the same place, up to 140 m away, and at times a
`0x01` PlayerVisual too. Removing them does not last either: the game puts them back within half a second.

- All of it ends in `0x2ea0370(store+0x568, notice)`, the insert; three callers: `ProcessSensorResults` (its last block, a PlayerVisual at
  `N+0x6a0` when the byte `N+0x736` is set, which the planner's `DSAIHTNPrimitiveTaskNotice` does), the visual path `0x2e96720` and the
  store's create slot `0x2e8f050`, which `AddNotice` (`0x2ea05a0`) calls. Every caller takes 0 as "nothing added". `AddNotice` itself only
  renews a notice that is there already.
- `DSMuleNoPerceptionKnowledgeComponent` sends its own MULE the message `MsgDSSetKnowledge` with kind 1 and the porter's place when bit 3 of
  the actor's `+0xea4` is set; it adds InCombat for as long as the actor's phase (`+0x110`) is 5, and empties a queue of notices
  (`+0x58`/`+0x60`) into the store (`0x2b2ac20`).
- `0x59` and `0x5a` have no name in `EDSKnowledgeType`.
- A MULE's own planner makes PlayerLastKnown (`0x55`) and `0x5a` when he lost the porter: he looks there and goes home. With these two held
  back he makes them again in every frame and stands in his fighting stance for good (live 2026-12-26).
- A camp's phase is the highest among its members (`0x2b60cc0`), so a camp calms down when they do.

## Hypotheses and their checks

| | Claim | Instrument | Proves | Disproves |
|---|---|---|---|---|
| H1 | `AI+0x3988` is the manager's context | `perc mgr` | every AI's `+0x3988` = `mgr+0xca7e8`, both globals equal | another value on an AI |
| H2 | the dependency set is an output | `perc ai` before and during a fight, `watch AI+0x20 1 w` | the porter's entity is in the set iff a threat record's object is `porter+0x170` | the porter in the set with no record (or the reverse) |
| H3 | the no-perception path holds a spawned MULE on the porter | execute watches at its branch sites during a follow fight, then `perc mute ... noop` | branch counts > 0, and the fight drops while muted | it fights on with the path muted |
| H4 | where the porter's threat record comes from | write watches on the free threat-slot objects (`AI+0xe50+i*0xf0`) before they are seen | the writer's stack (`0x2518030` / stimulus path / `0x2e905b8`) | |
| H5 | the player channel is a bottleneck | `perc filter ... count`, `perc ai` channels, an execute watch at `0x2e8dd89` | the channel holds 1 entry near the porter, 2 with a second Sam's stimulus, and only one notice a frame | 2 notices a frame |
| H6 | `N+0x560` gates the player per AI | `perc filter ... block1` | kind-1 calls rejected, other kinds go on, no new PlayerVisual knowledge | the MULE still gets PlayerVisual notices |
| H7 | a remote Sam can be made perceivable | `perc stim BODY id 1` | nodes whose source is the body's `+0x170` object with GameActorID 1 in the list, the player channel shows 2 | no node, or the channel never holds the body |
| H8 | the filter chooses which Sam | `perc filter ... swap 1` with H7 and the `lpredirect` id stand-in | a kind-1 knowledge item with GameActorID 1, the MULE closes on the body | |
| H9 | the records follow PlayerManager list 0 | `perc mgr` | record `i`'s `Player*` = list 0's `i`th | any record off its slot |

Writes are reversible: `perc filter off` and `perc mute off` put back only what is still the mod's, and `perc stim`
stops on its own (each node lasts 1.5 s). Never hand a stand-in `Player*` to the `AIManagerGame_sExportedGetPlayer*`
exports (for a Player without a record they read absolute 0xa8 / 0x10).

Not testable without more static work: whether the aural channel takes the same filter (no noise source the lab
can make), what `AI+0x2dd0` points at (a record or an object: `perc ai` shows both), and the layout of the knowledge
store `N+0x568` (its group count at `+0x28` is a guess; `perc ai` marks it as one).
