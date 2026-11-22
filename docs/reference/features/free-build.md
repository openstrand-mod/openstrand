# Free build

Every placement rule for structures turned off by the server's rule. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. The server side: [Presets and
settings](../../../world/README.md#presets-and-settings) in `world/README.md`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `free_build` (off by default; the launcher sets it from the server's rule).

With the server's policy `free_build=on`, the game's rules on where a structure may stand are off for every game that joins
through the launcher: too close to another structure, on each other, slopes, water, footing, obstacles, the chiral network
and the safe house's distance from camps. What is built this way stays where it was put instead of being settled, moved or
taken down. Bridges keep their rules for now. The change is thirteen single bytes of the game's code (`freebuild.h`,
`game_offsets.md`, "Free build"), made before a save is read; if any byte around them differs nothing is changed
(`FREEBUILD differs`). Structures clipped into walls or each other can trap a porter or a vehicle.
