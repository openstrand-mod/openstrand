# Enemies that target other players' Sams

Engineering reference for contributors making enemy AI notice and attack the bodies of other players (the partner's
body, the others' bodies, stand-ins) instead of only this game's porter.
Status: research record, superseded in part; written 2026-11-25 from static reading.

Since then (2026-11-26 and 2026-11-27, live, one copy): `targetinfo` and `aitarget` ran on MULEs. All four entities read
(the porter, a stand-in body and two MULEs) share one faction with no hostility bytes set
([ai-faction-hostility.md](ai-faction-hostility.md)). `aitarget` queues its `AlertForEntity` message on a MULE's AI, but
the AI's update empties the queue without reaching the handler or the faction gate `0x2518030`, so the message does not
make a MULE target another player ([write-watch.md](write-watch.md)). The mod therefore does not retarget enemies. It
runs each trap member in the game of the Sam it engages and shows the other games an asleep copy
([multi-sam-authority.md](multi-sam-authority.md); the status of that feature is in [STATUS.md](../STATUS.md)). The
route below ("Least invasive path", steps 2 and 3) is open only for kinds whose AI was not tested.

Target: DEATH STRANDING DIRECTOR'S CUT, Steam build 13300582. Addresses are RVAs (add the image base). Earlier notes:
[Whom a MULE notices](../mod/game_offsets.md#moving-a-mule-and-whom-its-ai-notices) and
[The resident Sam double](../mod/game_offsets.md#the-resident-sam-double-dsplayerakukanentity).

- [Summary](#summary)
- [How an AI knows an entity](#how-an-ai-knows-an-entity)
- [The current target](#the-current-target)
- [What AlertForEntity needs](#what-alertforentity-needs)
- [Damage and catches](#damage-and-catches)
- [Least invasive path](#least-invasive-path)
- [Lab commands](#lab-commands)
- [Unknown](#unknown)

## Summary

The AI does not keep a list of players. It keeps up to 32 threat records, each naming an entity by the entity's
`+0x170` object, and a current target that is such an object. Any entity with a `+0x170` object and a faction the AI is
hostile to can be put in that list; AlertForEntity is the game's own call that does it. The body the mod makes is a
`DSPlayerAKukanEntity` with no AI, controller, stimulus or player-state components, so it is not seen by the sensors
(as far as read), cannot be caught by a catcher and probably takes no damage. Whether it has a `+0x170` object and a
faction at all is the first thing to read live (`targetinfo`).

## How an AI knows an entity

- **Faction.** Entity `+0x178` is its `AIFaction`. A faction F is hostile towards G when the byte
  `F + 0x6c + G.index` is set, `G.index` being the int at `G + 0x28` (`AIFaction_ExportedIsHostileTowards`
  `0x2562f10`, two lines). The values for the porter, MULEs, soldiers and BTs are not known statically: `targetinfo`
  logs each body's index and each AI's 16 hostility bytes.
- **The `+0x170` object.** Every `Entity` (base size `0x330`) has it; `0x2a919c0` reads it under the entity lock
  (`+0x288`), and `0x2530000` reads it while setting bit `0x400` of the entity's flags (`+0x88`). Its virtuals used by
  the AI: `+0x30` an entity type (3 is skipped when a manager setting is on: `0x25400a0`), `+0x50` its faction,
  `+0xf8` its position, `+0x100` a second vector (velocity?). `0x2530070` reads `*(object+8)+0x178`, so `object+8`
  probably leads back to the entity. Its class is not known: `targetinfo` names it.
- **The threat records.** The AI's knowledge block K is AI `+0x180` (K+0 is the AI's own object). Records: 32 of
  `0xf0` bytes at K `+0xcd0` (AI `+0xe50`): `+0` the object, `+0xc` a state (3 when alerted), `+0x58` the last known
  position, `+0xc4` bit `0x2` in use, `+0xc5` bit `0x20` perfect information. `0x2518030(K, object)` finds or makes
  the record: it refuses the AI's own object, an object whose faction the AI's is not hostile to, and one the
  `0x25400a0` check skips; it then sets the wanted alert level (AI `+0x2d74`) to 3.
- **Sensors.** Perception is stimulus based: the image has `AIVisualStimulusComponent` (vtable `0x3d19d18`),
  `AIAuralStimulusComponent`, `AISmellStimulusComponent` on the perceived side and `AIVisualSensor` (vtable
  `0x3d4a9f0`), aural, haptic, proximity, radar and smell sensors on the AI side. The `AIManagerGame` exports that
  report "the player is seen/heard/identified" are about the local player only. The resident double's 15 components
  include no stimulus component, so a body made from it is not perceived through the sensors. How a sensor turns a
  stimulus into a threat record was not traced.
- **Stimuli by script.** `AIManager_sExportedCreateVisualStimulus` (`0x2562ec0` -> `0x25633f0`) takes an
  `AIVisualStimulusResource` (its float `+0x2c` non-zero) and an entity, reads the entity's `+0x170` object and makes
  a stimulus in the manager's pool (at most 0x200). Nothing in the game calls it except the export; a resource to give
  it would have to be borrowed (not found statically). The `aitarget ... stimulus` variant was therefore not built.

## The current target

The HTN task `AIHTNPrimitiveTaskSelectTarget` (vtable `0x3d55ca0`, run `0x25ca650`) takes its argument (an entity, or
an `AIDaemonMarker` whose `+0x20` it uses), turns an entity into its `+0x170` object (`0x2530000`) and calls
`0x2550750(K, object)`, which stores it at K `+0x2c50` (AI `+0x2dd0`) and pushes it on a history at K `+0x2c60`.
Nothing there checks that the object is a player's: a non-porter entity can be the target if the plan selects it,
and the plan selects among the known threats. Whether the MULE and soldier domains attack a target that is not the
player (cargo theft and the camp logic read the player) is unknown.

## What AlertForEntity needs

`AIIndividualComponent_ExportedAlertForEntity` (`0x34ef1e0` -> `0x34d59d0`) and its "with perfect threat info" twin
(`0x34ef1d0` -> `0x34d5a80`, used by `aware=alert`): component non-null, the component's owner (`+0x48`) not dead
(bit 7 of its flags byte `+0x88`), the entity's `+0x170` object non-null, then an `AIAlertForEntityMessage` (vtable
`0x3d44048`; `+0x28` the object, `+0x30` perfect, `+0x34` a float) is handed to the AI (`0x25487d0`). Its handler
(`0x24ffa60`) calls `0x2518030` (above), sets the perfect bit and, with a positive float, the position from the
object's `+0xf8`. So it needs of the body: a `+0x170` object, and a faction the AI is hostile to. No component of the
body is read.

## Damage and catches

- **Damage.** The porter's damage path is in `DSPlayerEntity` (its parameter and life components at `+0x54c0` /
  `+0x54e0`, `MsgDamage` handled there: [godmode.h](../mod/godmode.h)). The body is a `DSPlayerAKukanEntity` (a direct
  `Entity`, 46 of the first 60 virtuals differ from the porter's) without those components, so a hit on it probably
  does nothing. Not traced: how a MULE's melee or a soldier's shot finds what it hits.
- **Catches.** A catcher's "holds them" test (`0x26eb610`) takes an entity and needs a `DSPlayerController` at entity
  `+0x330` (less 0x20), then reads that player's state slot 16. The body has none (its class's own fields start at
  `+0x330`), so it cannot be caught. A catcher picks the local player (the boss notes, W4: 112 player-getter sites).

## Least invasive path

1. Read live (`targetinfo`): the body's `+0x170` object and faction, the porter's, and each AI's hostility bytes.
2. If the body has a `+0x170` object and a faction the AI is hostile to: `aitarget` puts it in the threat list with
   the game's own call. Watch whether the AI's target (`+0x2dd0`) becomes the body and whether the MULE walks to it.
3. If the body has no faction, or a friendly one: `Entity_ExportedSetFaction` (`0x2361d00`) with the porter's faction
   is the game's own setter. If it has no `+0x170` object, the object would have to be made, which is not understood.
4. Attacks that land on the body and catches need more than targeting (above); the alternative for those is the
   existing model: the enemy is made in the targeted player's own game (`games` in
   [boss trap options](../docs/design/boss-trap-options.md#targeting-pathing-and-awareness)).

## Lab commands

`mod/multitarget.h`; in `puppet.cargo`, lab only (`puppet_probe`).

- `targetinfo [N]`: lines `TARGETINFO body I LABEL entity .. class .. ai170 .. ai170class .. ai170back ..
  faction .. findex .. hostileto (16 bytes) controller .. controllerclass .. visual/aural/aicomp yes|no raw160 ..
  components ..`; body 0 is the porter. Then `TARGETINFO group K KIND` and one line per member (at most 8): `hostile to
  bodies 0:yes 1:no ...` and its AI: component, owner, dead, AI links, faction, `alert`, `wanted`, `alertby`,
  `target` (as `bodyI` when it is a body's object), and its threat records.
- `aitarget GROUP BODY` (experimental): AlertForEntity with perfect information for each member of registry group
  GROUP on body BODY of the last `targetinfo`. Refused when not lab, not on the game thread, the body gone or without a
  `+0x170` object with a vtable in the image; a member is refused when its AI component is not an
  `AIIndividualComponent`, not owned by it, dead, its two AI links differ, the AI not a `DSAIIndividual`, or the
  component or AI changed since the plan. Each member's AI is logged before, right after, 1 s and 5 s after.

## Unknown

- The class of the `+0x170` object and whether the body has one; the factions of the porter, the body, MULEs,
  soldiers and BTs.
- Whether the HTN domains of MULEs and soldiers attack a threat that is not the player.
- How sensors turn stimuli into threat records, and whether a body can be given a stimulus component.
- How a melee or shot hit is resolved to an entity, and whether a body can take `MsgDamage`.
