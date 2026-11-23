# install

Documentation folder for OpenStrand's shared install layout and logic. For contributors. The shared C++17 install code
lives in [`launcher/install.h`](../launcher/install.h) and [`launcher/install.cpp`](../launcher/install.cpp); Setup's
Windows wrapper lives in [`dist/`](../dist/README.md).

## Tests

```sh
make -C launcher test   # install_test.cpp and 17 MUTANT_INSTALL_* mutants
make -C dist test       # Setup core and release package checks
```

## Documentation

- Player install, update, repair, uninstall and scripted verbs: [docs/players/install.md](../docs/players/install.md)
- Install core, manifest, receipts, states and verbs reference: [docs/reference/installer.md](../docs/reference/installer.md)
- Release build and packaging: [docs/reference/release.md](../docs/reference/release.md)
- Test and verification records: [docs/verification/tools.md](../docs/verification/tools.md#installer-and-release-packaging)
