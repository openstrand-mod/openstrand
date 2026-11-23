# Collections

How to bundle structures you built into a shareable `DSK1-...` text string (or `.dsk` file) and import another
player's collection on an OpenStrand server. For players. Engineering details are in
[Collections (reference)](../reference/features/collections.md); the `DSK1` format is in
[Text and binary formats](../reference/formats.md#the-dsk-string-dsk1).

## Make a collection

Collections require a group OpenStrand server (`coop-world`); they are not available in solo play.

1. In the launcher, open **Play**, **My strand on this server**.
2. Choose structures in either way:
   - Select specific rows (**Ctrl** or **Shift** for multiple), then choose **Make a collection of selected** (with an
     optional name).
   - Choose **Collect near me** and enter a radius in metres (1 to 2000 m) to include every structure you built on that
     server within that distance of where your game last reported your position.
3. The launcher copies the `DSK1-...` string to your clipboard and writes a `.dsk` file in
   `%LOCALAPPDATA%\DeathStrandingCoop\collections\`.

Only your own structures built on that server can be included (not remnants, not other players' builds and not imports
from a linked server).

## Share a collection

Paste the `DSK1-...` string in chat or a forum, or send the `.dsk` file. Wrapped lines and spaces are accepted when
pasting.

## Import a collection

1. In the launcher, open **Play**, **My strand on this server**, **Import a collection**.
2. Paste the `DSK1-...` string or choose **Load .dsk file...**.
3. Choose placement:
   - **Here:** places the structures around where your game last reported your position, rotated to your facing when
     known. Requires that your game reported a position within the last 10 minutes and that the server knows at least
     one positioned object within 1.5 km.
   - **Original place:** places the structures at their original coordinates and areas.
4. Choose **Import**.

The launcher reports how many structures were created and lists any left out with the reason. Imported structures count
toward your server limits and appear in your game (and other players' games when shared) under `"<Your name> · collection"`
so your own game builds them like other players' structures (`build_received`).

## Limits

- At most 200 structures and 16384 characters per collection; every structure must lie within 2 km of the anchor.
- Who may import is controlled by the server's `import` rule (`everyone`, `members`, `owner` or `nobody`).
- An import that would take you over 4000 objects on the server is refused whole.
- Structures closer than the server's `spread` distance to an existing structure of the same kind in the same area, or
  outside map bounds, are omitted.
- When you are alone on a server, the game does not send your facing, so a collection made near you has no heading and
  an import **Here** keeps each structure's original rotation.
- Imported structures built via `build_received` skip the game's normal spacing and area checks and can overlap
  existing structures in your world.
- Collections cannot be created or imported from inside the game; use the launcher.
