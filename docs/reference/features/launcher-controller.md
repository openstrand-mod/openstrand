# Controller navigation in the launcher

How the launcher is used with a game controller: the button mapping, the focus model, the on-screen keyboard and the
code that carries them. Engineering reference. Paths are relative to the repository root. The player's view:
[Using a controller](../../players/launcher.md#using-a-controller). Status:
[STATUS.md](../../../STATUS.md#launcher-controller).

- [What it does](#what-it-does)
- [Buttons](#buttons)
- [Focus and controls](#focus-and-controls)
- [Typing](#typing)
- [Public servers page](#public-servers-page)
- [Popups and message boxes](#popups-and-message-boxes)
- [Steam Deck](#steam-deck)
- [Code and tests](#code-and-tests)

## What it does

Every page (**Play**, **Saves**, **Challenges**, **Jobs**, **Settings**, **About**), every popup the launcher opens
(group server views, owner window, choices screen) and every message box can be used with an XInput controller. The
launcher polls the first connected pad every 33 ms, **only while one of its own windows is in front**. A game, or any
other program, in front never receives the launcher's reading and the launcher never reads the pad then.

XInput is loaded by name at run time (`xinput1_4.dll`, then `xinput1_3.dll` and `xinput9_1_0.dll`, from the system
folder only). Without it, or without a pad, the launcher behaves as before. A pad is searched once a second while none
is connected.

What is held when a window comes to the front (a button pressed in the game, a stick leaned on) is ignored until it is
let go, so a press that began elsewhere does nothing here.

## Buttons

| Pad | Launcher page | Popup | Message box | On-screen keyboard |
|---|---|---|---|---|
| D-pad, left stick | Move the focus | Move the focus | Next or previous button | Move over the keys |
| **A** | Press the focused control | Same | Press the focused button | Type the key |
| **B** | Back to **Play** (nothing on **Play**) | Close without choosing (as Esc) | Cancel, else No, else OK | Cancel, field unchanged |
| **LB**, **RB** | Previous, next page (wraps round) | Nothing | Nothing | **LB**: Shift |
| **Start** | **Play** page: the main button (Open lobby, Host, Join or Play solo); another page: go to **Play** first | Nothing | Nothing | Done |
| **X** | Nothing | Nothing | Nothing | Erase |
| **Y** | Nothing | Nothing | Nothing | Space |

**B** on **Play** does nothing so that a stray press never leaves a lobby. **Start** from another page only moves to
**Play** and focuses its main button; a second press starts it.

A held D-pad direction or stick moves at once, again after 400 ms, then every 110 ms (`Timing` in `launcher/padnav.h`).
The stick counts as pushed from about half its range and as released below a quarter, so a stick resting off centre does
not flutter. The D-pad wins over the stick; the stick's stronger axis picks its direction.

## Focus and controls

The focus moves over the controls that are visible, enabled and take Tab, by their position on screen, not their Tab
order: from the current control, among those whose centre lies in the pressed direction, the ones that overlap the
current one across the movement first, then the one whose facing edge is nearest (a wide list or field does not win
over a small control just because its centre is nearer), then the one nearest across the movement, then by centres.
When nothing lies that way the focus stays (**LB** and **RB** change the page). The tab strip is not a stop; the page
buttons replace it.

A press while the focus is somewhere the pad cannot use (after a mouse click on the tab strip, or on a new page) only
shows where the focus is: the first control, or the main button on **Play**. When the control the pad was on is
switched off under it (**Refresh** while the list is read), that press moves to the nearest control instead, and the
focus returns to the control itself when it is on again.

| Control | Up, Down | Left, Right | A |
|---|---|---|---|
| Button, check box, radio button | Move | Move | Press (a radio button chooses itself) |
| Text field | Move | Move | Open the [on-screen keyboard](#typing) |
| List | Move the selection, leaving at its first and last line | Move | **Play** lists (hosts, public servers): join that entry (as Enter); other lists: nothing |
| Drop-down, closed | Move | Change the value | Open the list |
| Drop-down, open | Choose in the list | Nothing | Accept (**B** puts the old value back) |
| Read-only text (job details) | Scroll, leaving at its ends | Move | Nothing |

Selection changes send the same notification as a click, so the page reacts as it does for the mouse.

The focus is shown by Windows' focus rectangle (Windows hides it until the keyboard is used, so a pad turns it on)
and by a two-pixel frame in the system highlight colour around the control. The frame goes when the keyboard or mouse
is used.

## Typing

A text field opens the launcher's on-screen keyboard (**A** on it). It is a popup whose keys are buttons, so the pad
moves over it like over any control (`Osk` in `launcher/padnav.h`).

- Rows: digits, `qwertyuiop`, `asdfghjkl-`, `zxcvbnm./:`, then **abc/ABC** (Shift), **Space**, **Paste**, **Clear**
  and **Back**, then **Done** and **Cancel**. Shift gives capitals, `_ , ? ;` and `! @ # $ % & * + = ~`. The keys
  reach every character of an address, an invite link, a name and a Tailscale host name.
- **Paste** appends the clipboard's text, in letters of any language: an invite or a job string copied elsewhere (a phone, the
  Steam Deck's desktop) does not need typing. Line breaks and characters that do not show are dropped.
- A number field (`ES_NUMBER`: ports, sizes, volume) gets digits only, with no Shift, Space or Paste.
- The field's own length limit applies, counting characters. Existing text with other characters is kept and erased by
  whole characters.
- **Done** (or **Start**) writes the field, which sends the same change notification as typing. **Cancel** (or **B**)
  leaves it.

**Choice for text fields:** the launcher offers its own keyboard on every platform instead of calling the Windows touch
keyboard, which is not reliable under Wine or Proton. On a Steam Deck, Steam's own keyboard (Steam + X) works in any
text field as well, and the launcher does not interfere with it. Read-only text is read, not typed into.

## Public servers page

**Play**, choice **Public servers** ([list](public-servers-list.md), [quick join](public-servers-list.md#quick-join)).
Every control is reachable and usable with the pad:

| Control | Pad |
|---|---|
| **Public servers** (radio button) | **A** chooses it and reads the list when an address is set |
| Directory address | **A** opens the on-screen keyboard (`:` `/` `.` `-` and, with Shift, `_` are on it); **Paste** adds an address copied elsewhere; **Done** writes the box |
| **Refresh** | **A** reads and pings the list. While it runs the button is off; the focus comes back to it when the list is shown |
| **Region** drop-down | Left and Right change the region; **A** opens the list, Up and Down choose, **A** accepts, **B** puts the old one back |
| **Join the best server in this region** | **A** asks the directory for a server and joins it (off until a list names regions) |
| The list | Up and Down move the selection and leave at its first and last row; **A** joins the selected server |
| **Join selected server** | **A**, or **Start** from anywhere on **Play**; off until a server that answered and is not full is selected |

Down from the address, or from **Refresh**, reaches the region row before the list; Down from the list's last row
reaches **Join selected server**. The list's rows are the same as with the mouse: **A** on a row does exactly what the
button does, so a server that did not answer or is full is not joined.

## Popups and message boxes

Popups (`runPopup` in `launcher/main.cpp`) use the same focus rules, each over its own controls; the launcher behind
them is disabled and gets nothing. Message boxes (the launcher's confirmations and the system's own `#32770` dialogs of
this program) use the system's dialog navigation: the D-pad sends `WM_NEXTDLGCTL`, **A** clicks the focused button,
**B** clicks Cancel, else No, else OK. File choosers and other windows of the program are left to the mouse and
keyboard.

## Steam Deck

**Untested.** Nothing here has been run on a Steam Deck or under Proton. The mod's game build is likewise unknown
there: whether the mod runs on a Steam Deck is a separate open question
([features.toml](../../status/features.toml), `launcher-controller`). The design assumes only that Proton exposes the
built-in controls as an XInput pad to a Windows program, which Steam's default controller layout does for games; under
the desktop layout (mouse and keyboard emulation) the launcher is used as with a mouse and keyboard and the pad
mapping never sees a pad.

## Code and tests

| File | Role |
|---|---|
| `launcher/padnav.h`, `launcher/padnav.cpp` | The portable core: `Mapper` (buttons, stick, repeat timing), `pageStep`, `moveFocus`, `firstFocus`, `focusAfterLoss`, `decide` (what each button does in each scene on each kind of control, `Widget::JoinList` for a list that **A** joins) and `Osk` (the on-screen keyboard). |
| `launcher/padnav_test.cpp` | The game-free test: `make -C launcher padnav-test`. It runs the core against scripted pad states and rectangle layouts (including the Public servers page as `render` lays it out) and kills 20 mutants (`MUTANT_PADNAV_*`). |
| `launcher/padnav_win.h` | The thin Windows side: XInput loaded by name, the kind of a control, the focusable controls and their rectangles, the focus frame. |
| `launcher/main.cpp` | The glue (`padPoll`, `padAct`, `typeWithPad`): the 33 ms timer, the choice of scene, and carrying out each `Action` with window messages. |

The Windows side is compiled with the launcher (`make -C launcher all`) and is not run by any automated test: it needs a
window and a pad. The first run on Windows with a real controller is the open check
([STATUS.md](../../../STATUS.md#launcher-controller)).
