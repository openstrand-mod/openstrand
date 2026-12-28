# Co-op saves and test saves

How OpenStrand keeps co-op saves separate from your ordinary Steam saves, how to copy or back up saves, and how to use
test saves. For players and testers.

- [Co-op saves and ordinary saves](#co-op-saves-and-ordinary-saves)
- [Copying your Steam saves into co-op](#copying-your-steam-saves-into-co-op)
- [Backing up co-op saves](#backing-up-co-op-saves)
- [Using test saves](#using-test-saves)
- [Command-line flags for test saves](#command-line-flags-for-test-saves)

## Co-op saves and ordinary saves

OpenStrand stores its own saves, settings and profile in `%LOCALAPPDATA%\OpenStrand\redirect-data\`. Your
ordinary Steam saves are never written while playing through the launcher. Starting the game directly from Steam
without the launcher runs with OpenStrand off and uses your ordinary saves.

Uninstalling OpenStrand removes the installed files (the proxy in the game folder, the mod and the launcher's `app\`
folder) and keeps your co-op saves, settings, player key and logs in `%LOCALAPPDATA%\OpenStrand\`. Delete
that folder manually if you want to remove them.

## Copying your Steam saves into co-op

To continue from your existing story progress instead of starting a new co-op save:

1. Close the game.
2. In the launcher, open **Saves** and choose **Copy my saves into co-op**.

The launcher reads your ordinary checkpoints without modifying them and copies them into your co-op folder. The game's
settings and key bindings are copied too if your co-op folder does not already have them. Any previous co-op saves move
to `backups\before-import-<time>` inside `%LOCALAPPDATA%\OpenStrand\`.

## Backing up co-op saves

1. Close the game.
2. In **Saves**, choose **Back up**.

Backups are saved under `%LOCALAPPDATA%\OpenStrand\backups\`. Symbolic links, reparse points and hard-linked
save files are refused. **Back up** does not copy `player.key`; back up that file separately if you play on servers
with player keys.

**Back up** keeps the newest 5 backups it made and removes older ones; copy a backup out of `backups\` to keep it.
It removes only folders that hold its own marker file (`openstrand-backup.json`), in order of a number the marker
carries, so a wrong clock does not make a new backup count as old. It never removes the folders that hold saves moved
aside (`before-import-<time>`, `before-test-save-<time>`, `before-save-repair-<time>`), backups made by an earlier
launcher, or anything else you put there.

## Using test saves

Test saves let you jump to a chosen point in the story without playing there first. They are distributed as a separate
zip beside each release (`openstrand-test-saves-<version>.zip`) and are never stored in this repository.

The launcher has no buttons for them (they are for testers): use its command line.

1. Download `openstrand-test-saves-<version>.zip` from the releases page and place it beside `openstrand.exe` (do not
   extract it; an extracted `test-saves\` folder beside the launcher is also accepted).
2. Close the game. In PowerShell, in that folder, run `.\openstrand.exe --list-test-saves` and then
   `.\openstrand.exe --use-test-save <id>`.
3. Start the game from the launcher and choose **Continue**.

What happens when you install a test save:

- The launcher verifies every file's size, SHA-256 hash and checkpoint format before changing anything. A damaged or
  modified pack is refused whole.
- Your previous co-op saves move to `backups\before-test-save-<time>` (never deleted). Your co-op settings and key
  bindings stay.
- Each checkpoint is re-signed for the account currently signed in to Steam. Your ordinary Steam saves are never
  opened.

### Test saves the game called corrupted

In the 0.1.0-alpha.1 test saves, 36 of the 63 checkpoints of **Complete: 100% save set** (including the one
**Continue** loads) had damaged last bytes, and the game said "Save data is corrupted, and cannot be loaded." The
launcher now repairs them: at each start (with the game closed) it checks your co-op saves, including a copy a host
sent you, and repairs every one of those checkpoints. The damaged files are kept in `backups\before-save-repair-<time>`
and a message says how many were repaired. Using that set again from the 0.1.0-alpha.1 zip installs the repaired
files. Other saves are never changed.

## Command-line flags for test saves

All the ways to call it:

```powershell
.\openstrand.exe --list-test-saves
.\openstrand.exe --use-test-save <id>
.\openstrand.exe --test-saves-pack <path> --use-test-save <id>
```

Exit codes: `0` done, `1` failed (unknown ID, no Steam account or unwritable folder), `3` pack missing or damaged, `4`
game running.
