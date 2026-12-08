# Death Stranding live harness

One entry point drives one or two disposable game copies through a scenario and prints one JSON verdict:

    python3 tools/dskit/live/run.py <solo_smoke|peer_free|own_ab|keys|idle> --tag TAG
        [--mod DLL] [--proxy DLL] [--slots 0,1] [--watch-s N] [--env K=V ...]
        [--mode peer|own|own8|owna] [--partner EXE] [--replay FILE] [--steps FILE] [--allow-focus] [--settle-s 30]

Everything PC-specific comes from `tools/dskit/dsconfig.py` (the copies' folder, Steam, the Windows Python, the state
folder, `DSKIT_SESSION`); slot folders are `s0`, `s1` under the copies' folder. Output:
`<state>/runs/<session>-live/<tag>/` (`verdict.json`, run files, dialog/module map/stacks on a finding, mod log, presence,
shots, partner log, save baseline). Stdout is the verdict; exit 0 only on pass (1 = ran and failed, 2 = refused before launch).
The `solo_smoke` and `own_ab` scenarios need the partner stand-in (`coop-partner.exe`, built from `mod/`): `--partner` or `$PARTNER_EXE`.

Verdict: `{scenario, tag, pass, checks{}, crash, hang, stall, saves_unchanged, slots_verify, durations, artifacts[]}`
plus `details`, `notes`, `error`, `exit`, `missing_checks` when present. A run passes only if every check is true, every
required check of the scenario exists, no detector fired, saves are unchanged (immediately and after the settle wait) and both
slots verify. A run with no checks cannot pass.

Always: save baseline (snapshot_saves) before launch; launch and stop through launch_instance / stop_instance (identity
checked); a check that no test copy's ds.exe is left running; `snapshot_saves.compare_now` after stop and after the settle wait; `verify_sources` for s0 and s1.

Detectors (every ~2.5 s while the harness waits): the game's ERROR dialog (win/dialog.py; address resolved with win/modmap.py),
a Not Responding window (2 consecutive polls), the mod's `STALL` log line, process exit. On any: dialog text, module map,
stacks and a screenshot are saved and the run ends (then the normal teardown).

Keyboard: before every `keys` step the foreground window must belong to the copy. A Windows Firewall prompt (PickerHost.exe,
FirewallNotificationDialogServer.exe) holding the foreground gets its Cancel pressed (Cancel = block) and
is recorded in the run; any other foreground refuses the input (`input_allowed` false). `focus` steps need `--allow-focus`.

Layout: `run.py` entry, `cli.py` arguments, `liveenv.py` paths, `runner.py` lifecycle, `scenarios.py`, `instance.py` one copy,
`detectors.py`, `foreground.py`, `verdict.py`, `deploy.py` (--mod/--proxy), `host.py` (the only Windows access), `win/` native
helpers. Tests: `tests/test_live.py` (fake host; includes mutants that blind each detector).

## Proxy variants (avrt)

`--proxy` picks the layout from the DLL's file name: `d3dcompiler_47.dll` (renames the game DLL; the original
layout) or `avrt.dll` (the release name: the game's own `d3dcompiler_47.dll` stays, hard-linked to the source as
provisioned, plus a private `avrt.dll`). A slot in the other variant is switched with `redirect_support.switch_variant`
(also `deploy_redirect.py --switch --variant V --proxy DLL [--apply]`); switching back needs the proxy that was replaced
(its hash is kept in the avrt record as `previous_proxy_sha256`) and restores the old layout and record byte for byte.
The record names the variant (absent = legacy d3dcompiler_47); `verify_sources` accepts exactly one layout per record and
refuses both proxies present. Probes and launch proofs are keyed to the deployed proxy file (`proxy_file()`).
