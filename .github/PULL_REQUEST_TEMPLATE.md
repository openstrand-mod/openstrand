## Summary

<!-- What this changes and why. Link the issue or the task id from docs/TASKS.md. -->

## Part

- [ ] Story mode
- [ ] Post-story mode
- [ ] Foundation (server, OpenStrand link, launcher, Setup, relay, proxy)
- [ ] Documentation or research only

## Checks run

- [ ] `make test` passes (locally at least the groups this touches, such as `make test-world`; CI runs all)
- [ ] `make all` builds
- [ ] The docs link check in [docs/STYLE.md](https://github.com/openstrand-mod/openstrand/blob/main/docs/STYLE.md#checklist) passes
- [ ] New protections have a mutant that fails its test
- [ ] Wire identity rewritten (`python3 mod/build_id.py --write`) if a listed source changed

## Live evidence

<!-- None, or: what ran in the game, how (copies, PCs, players, network, server), and what was read back (process
     memory, the mod's log, the server's records). Say what still needs a live check by a maintainer or a tester. -->

## Documentation and status

- [ ] The documents that describe the changed behaviour are updated
- [ ] `docs/status/` updated and `tools/status.py` run, if a feature's status or a task changed
- [ ] Live results recorded in `docs/VERIFICATION.md`, if any
- [ ] No game files, saves, logs, dumps or personal details in the change
