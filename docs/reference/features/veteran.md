# I have played this before

Things the game shows a player again and again go by themselves or stay away. For players who know the game. Each is its own setting, off by default, and each player's own: nothing is sent,
nobody else is affected, and every step still runs, so what a delivery or a scene gives is given. Works in every mode and alone.

Configuration: `skip_bt_camera`, `hide_tips`, `skip_results`, `skip_loading_wait`, `skip_scenes`, `cargo_labels`. In the launcher: Group settings, **I have played this before**.

| Setting | Launcher | What it does |
|---|---|---|
| `skip_bt_camera` | No camera swing at BTs | The camera does not swing round to the scanner when BTs come near |
| `hide_tips` | No tip cards | The big cards with tips on the right of the picture stay away |
| `skip_results` | Pages after a delivery go by themselves | The likes, the score and the grade after a delivery run through without a key |
| `skip_loading_wait` | Loading screens close by themselves | A loading screen that is done does not wait for "Resume Game" |
| `skip_scenes: "repeated"` | Skip cutscenes by themselves: Scenes the game repeats | The scenes on the game's own list of repeated ones are skipped once they begin |
| `skip_scenes: "all"` | Skip cutscenes by themselves: Every cutscene | Every scene the game lets a player skip is skipped |
| `cargo_labels: "few"` | Labels on loaded cargo: One of each kind | Of the packages on a vehicle or a floating carrier one of each kind keeps its name, box and strand of light |
| `cargo_labels: "none"` | Labels on loaded cargo: None | None of them has any |

## How it works

The code is `mod/flow.{h,cpp}` (pure, `flow_test.cpp`) and `Runtime::tickFlow` (`mod/mod_runtime_cutscene.cpp`). Everything uses what the game has for it.

- **The camera.** The game has an option for it (the profile value `OdradekDemoSkip`, in its Game options). The mod sets that option and the two marks the player system keeps for "seen
  already", once a second, because a load brings the save's own back. If the player changes any of the
  game's options while the setting is on, the game keeps this one on too; it is in the game's own Options, Game.
- **The cards with tips.** The game has an option for these too (the profile value `ShowTutorialTelop`; **Tips Display** in its Game options): always, each once, or never. The mod sets never,
  once a second, because a load brings the save's own back. The few cards the game shows whatever the option says still come, and every tip can be read in the cuff links.
- **The pages after a delivery.** The results object of the UI hub has an auto-skip of its own, which the game switches on while the skip key is held and off again at every delivery. The
  mod holds it on. The last page waits for a confirmation, and the mod gives it once per delivery.
- **Loading screens.** The game marks a loading screen that only waits for the player. Once that held for 0.8 s the mod gives the screen the same press a key does, on the game's own
  thread, after checking the function (`areachange.h`, which a group's travel uses too).
- **Cutscenes.** The game counts how often 400 of its scenes were seen, the ones it shows again and again: `repeated` means those. A scene is skipped through the game's own skip, 0.4 s
  after it began, and 3 s after when other players are near and [cutscenes are followed](cutscene-follow.md), so that they hear of it. In a group with a [vote](cutscene-vote.md) it casts this player's
  vote instead. A scene that goes on after a film in it is asked again, every 4 s, eight times at most. A scene the game does not let a player skip plays.
- **Labels on loaded cargo** (`mod/cargolabels.{h,cpp}`, `cargolabels_test.cpp`, `mod/mod_runtime_labels.cpp`). The game marks every package its porter has carried once, from 200 m, so a
  full truck stands under a cloud of the same words. Five times a second the mod lists the packages that lie on a vehicle or a floating carrier, and leaves their records out of the
  HUD's list of markers before the game sorts it, the way the game leaves one out itself. `few` keeps one for the same thing of the same order on the same vehicle. The package Sam is reaching for,
  cargo on the ground, other players' and MULEs' cargo, bodies, goals and the marks of vehicles are never touched. The game's own option **Show Markers** hides every marker instead. It is for
  less clutter: 42 labels took 0.2 to 0.3 ms a picture on the PC they were measured on.

## On the other stores' versions

The Epic Games Store's version has all of it. On the Xbox app's version the camera, the loading screens and skipping **Every cutscene** are there; the pages after a delivery and the list of
repeated scenes are not found in that build yet, so those two do nothing.

## What it does not do

Animations of Sam himself (picking a case up, loading the back, getting up) are not cutscenes and play as before: no way to shorten them was found that leaves the cargo right.
