# Changelog

User-visible changes in each OpenStrand release, newest first. For players and server hosts. Feature-by-feature
verification status is in [STATUS.md](STATUS.md).

## v0.1.1-alpha.1 (closed alpha; prepared, not yet published)

Live shared world in group play, plus graphics and overlay fixes. Full notes:
[docs/releases/v0.1.1-alpha.1.md](docs/releases/v0.1.1-alpha.1.md).

- Live structure build/dismantle sync, server-only world mode (`world`), dropped cargo sharing (`cargo`), free build
  (`free_build`), shared structure upgrades and full road paver contributions.
- Text chat (**Y**), other players on the map, server page (**P**), keys page (hold **F1**), test mode's switches on
  **F3** (blood, stamina and the porter's battery now kept full), pings (**B**), likes (**L**) and HUD markers for far
  players.
- Other players' gear, carried cargo, vehicles, floating carriers, riding along (**J**) and towing carriers (**J**).
- Shared MULEs, alerted camps, destroyed gazers, timefall (`enemies`), orders taken together, crowd LOD scaling
  (default 15 drawn, 0–32 configurable) and server capacity raised to 65536 accounts / 1024 concurrent players.
- Fixed graphics settings resetting on launch, overlays/capture tools (such as Discord) closing the game, and floating
  Odradek arms when players arrive or leave view.

## v0.1.0-alpha.1 (2026-11-18, closed alpha)

First closed alpha release for outside testers. Full notes:
[docs/releases/v0.1.0-alpha.1.md](docs/releases/v0.1.0-alpha.1.md).

- Single-file Setup installer (`DeathStrandingCoop-Setup.exe`) with build verification, atomic receipt-tracked
  install/update/repair/uninstall, portable zip package and optional signed test-save packs.
- Windows launcher (**Play**, **Saves**, **Settings**, **About**), OpenStrand server (`coop-world`), player proxy
  (`avrt.dll`) and mod (`mod.dll`) with the publisher's online service blocked and separate co-op saves.
- Group play over the relay, private strand server with player keys, **F2** bug marks and redacted diagnostics zip
  export, test mode material drops (**U**), and early route challenges (`DSR1`) and collections (`DSK1`).
