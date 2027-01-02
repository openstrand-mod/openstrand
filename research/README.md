# Research

Engineering reference for contributors: static reading of the game executable and the notes that led to features. One
line per document. The date and status are those the document states for itself; the current state of each feature is
in [STATUS.md](../STATUS.md), the evidence in [VERIFICATION.md](../docs/VERIFICATION.md) and the addresses in
[game_offsets.md](../mod/game_offsets.md). A research record is not rewritten when later work supersedes it: a
"Since then" note at its top links the newer record.

| Document | Answers | Date | Status |
|---|---|---|---|
| [spawn-atlas.md](spawn-atlas.md) | How every enemy and boss kind is made, the cheapest route to spawn it at will, and the limits | 2026-11-24 | Planned |
| [multiple-bosses.md](multiple-bosses.md) | Which bosses can be alive together and how the catcher manager allows it | 2026-11-24 | In development |
| [multi-higgs.md](multi-higgs.md) | Whether more than one Higgs can exist and release cleanly | 2026-11-26 | In development |
| [human-bosses-open-world.md](human-bosses-open-world.md) | How Higgs and Cliff are created and what an open-world spawn needs | 2026-11-23 | Planned |
| [open-world-spawners.md](open-world-spawners.md) | How the game adds actors; catcher, MULE, whale and titan traps in the open world | 2026-11-23 | Research record, superseded in part |
| [debug-spawners.md](debug-spawners.md) | Mechanisms and limits of the debug menu's spawners (MULEs, vehicles, cargo, BTs, weather) | 2026-11-22 | Research record, superseded in part |
| [vehicle-spawn.md](vehicle-spawn.md) | Why a requested vehicle actor got no body | 2026-11-23 | Research record, solved |
| [boss-on-demand.md](boss-on-demand.md) | Starting a chosen Boss Battle replay on demand, from the private room | 2026-11-22 | Research record, superseded in part |
| [boss-options-research.md](boss-options-research.md) | The executable controls behind boss health, non-lethal catches, calm bosses, whale behaviour and tar | 2026-11-25 | Planned |
| [enemy-options-research.md](enemy-options-research.md) | The executable controls behind the missing enemy trap options | 2026-11-25 | Planned |
| [whale-hold.md](whale-hold.md) | How to hold a whale near an anchor | 2026-11-25 | Planned |
| [patrol-path-registration.md](patrol-path-registration.md) | How the game registers patrol paths and how the mod can add its own | 2026-11-26 | In development |
| [multi-sam-targeting.md](multi-sam-targeting.md) | How enemy AI can notice and attack other players' Sams | 2026-11-25 | Research record, superseded in part |
| [multi-sam-authority.md](multi-sam-authority.md) | Why one game runs an enemy and the others show a puppet | 2026-11-27 | In development |
| [ai-faction-hostility.md](ai-faction-hostility.md) | Why faction checks rejected alerts on MULEs, and how perception and targeting work | 2026-11-25 | Planned |
| [write-watch.md](write-watch.md) | Using the write watch to find which code writes an address | 2026-11-27 | In development |
| [pvp.md](pvp.md) | Mechanics, validation and safety of hostile mode and races | 2026-11-23 | Research record, built since |
| [jobs-content.md](jobs-content.md) | Which game content can become jobs, and how each starts | 2026-11-23 | Research record, built since |
| [interaction-prompt-re.md](interaction-prompt-re.md) | How the game's own interaction prompt is selected and drawn, and how a mod shows one over another player's body | 2026-12-02 | Planned |
| [interaction-prompt-hud-re.md](interaction-prompt-hud-re.md) | A second study of the same prompt: the HUD widgets, a positioned prompt, custom text, the key glyph and the player details card | 2026-12-02 | Planned |
| [audio.md](audio.md) | Where the game's sound engine is, how Sam's voice is made and played, and how another game's sounds can be re-posted on a remote body (from Stranded Together, read again in the atlas) | 2026-12-10 | Research record |
| [human-bodies.md](human-bodies.md) | One skeleton for every human, the shared movement networks, the solid porter body, Sam's resources, the cloned-player fault and the player system's sleep gate | 2026-12-10 | Research record |
| [bt-multi-sam.md](bt-multi-sam.md) | How gazers, hunters and catchers can react to several Sams, with authority and puppets | 2026-12-02 | Planned |
| [cargo-identity-re.md](cargo-identity-re.md) | The game-side questions behind the case ledger's cargo identity | 2026-12-02 | Research record |
| [enemy-perception.md](enemy-perception.md) | How an enemy perceives the porter: nine hypotheses and their lab instruments | 2026-11-29 | Research record |
| [enemy-perceive.md](enemy-perceive.md) | Stage 1 of enemies that perceive every Sam | 2026-12-10 | Research record |
| [lpredirect-global-subsystems.md](lpredirect-global-subsystems.md) | Which parts of the AI manager's tick read the local player | 2026-11-28 | Research record |
| [mule-engage.md](mule-engage.md) | What wakes a MULE into a fight and what says it is fighting | 2026-12-02 | Research record |
| [mule-hits.md](mule-hits.md) | Damage paths and hits on MULE puppets | 2026-12-02 | Research record |
| [world-mule-authority.md](world-mule-authority.md) | The world's camp MULEs and Demens under authority and puppets | 2026-12-02 | Research record |
