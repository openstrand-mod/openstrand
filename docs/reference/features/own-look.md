# Your own look

A player who starts from another player's save (the host's save, taken once or at each start) loads the host's glasses, cap, suit
colour and worn head items. The mod remembers the player's own look and puts it back. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md).

Configuration: `keep_own_look` (on by default in every mode), `look_player` and `look_from_other` (written by the launcher). The launcher has a
box "Keep my own look in the host's save" under Group settings; it writes `"keep_own_look":false` only when the box is off.

## What the player sees

- Your Sam wears your own glasses, cap, suit colour and head items after the world has settled, not the host's.
- What you change at a locker or Fragile's becomes the look that is remembered.
- A head item the save does not list cannot be put on; the log names it ("not in this save's accessory list") and it stays remembered.
- The status screen row "Your own look" says whether a look is remembered and how often it was put back.

## How it works

- `ownlook.h`, `ownlook.cpp` (game-free; `ownlook_test.cpp`, 15 mutants, `make -C mod ownlook-test`): the look is the six outfit bytes of the
  inventory (`+0x4BDC..+0x4BE1`) and the worn flag of each cosmetic accessory entry (64 entries of 0x40 bytes, type at `+0`, flag at `+0x1D`).
  `Keeper::tick` runs every tick of the game thread.
- **Remembering.** Only in a world whose look is the player's own: an own start, or after a start from another player's save once the look
  has changed from what was loaded. A look is taken when it reads the same twice, 2 s apart. It is saved as `own-look-<account>.txt` in the
  mod's story folder (one line, replaced as a whole).
- **Putting back.** When the launcher says (`look_from_other`) this start loads another player's save, the keeper waits 3 s after the
  world settles, then writes the remembered look: take-offs before put-ons, one byte at a time, each address checked against the
  inventory's outfit bytes or an accessory's worn flag (`writable`), the entry's type read again before its flag is written, every write read back
  after 1.5 s, at most 3 rounds, at most 5 writes per field in 10 s. When the rounds fail the fields are held until the game changes them itself,
  and the status row says so. Nothing is written while a menu, event, Photo Mode or loading screen is up.
- **Nothing remembered yet.** Nothing is written; only the fields the player changes afterwards are learned.
- **Never forced.** An accessory the save does not list is not put on.
- `mod_runtime_ownlook.cpp`: the glue. Five sites of the game's inventory update are pinned (`codepins.h`); a mismatch turns the feature off with a
  reason in the log and on the status screen. The inventory is found through `looks.h` `inventoryOf`.
- The launcher sets `look_from_other` when the active playthrough still holds the host's save as taken (`Store::stillHostCopy`).

## Not proven

Nothing ran in a game. Open: whether the game dresses the porter from a changed worn flag without another trigger; whether the first
world after a start brings the host's look before or after the 3 s settle.
