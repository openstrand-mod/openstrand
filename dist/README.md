# dist

Windows Setup installer (`OpenStrand-Setup.exe`) wrapper, package notices and the PowerShell diagnostics
exporter (`diag.ps1`, `diag-rules.json`). For contributors.

- `installer.c`, `setup-core.h`, `sha256.h`, `installer.rc`, `installer.manifest`: Setup executable and embedded
  payload verifier.
- `openstrand-setup.ps1`, `install-state.ps1`: CLI verb forwarding and desktop integration (shortcut, invite links,
  firewall rule). The window is the launcher's (`openstrand.exe --setup window`, `launcher/setup_window.h`).
- `installer-gui.ps1`: the plain window for a PC that cannot draw that one.
- `diag.ps1`, `diag-rules.json`: diagnostics exporter embedded as launcher resources.
- `README.txt`, `THIRD-PARTY-NOTICES.txt`: files included in release packages.

## Tests

```sh
make -C dist test   # setup_core_test.c, dist/test_dist.py (4 mutants), tools/test_release.py
```

## Documentation

- Setup and diagnostics exporter reference: [docs/reference/installer.md](../docs/reference/installer.md)
- Player install guide: [docs/players/install.md](../docs/players/install.md)
- Bug reporting and diagnostics: [docs/players/troubleshooting.md](../docs/players/troubleshooting.md)
- Verification records: [docs/verification/tools.md](../docs/verification/tools.md#installer-and-release-packaging)
