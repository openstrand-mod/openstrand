# OpenStrand server directory

A separate C++ service and static website for listing opt-in OpenStrand servers. For contributors.
It shares the server's JSON parser, Ed25519 implementation and signed-request checker. It stores no keys or worlds.

```sh
make -C directory all                 # build/openstrand-directory, native host executable
make -C directory directory-test      # socket-free protocol, mutants and static page tests (Node when available)
make -C world directory-socket-test   # real service and server integration, placement and region group; no game needed
```

The directory tests also run through `make -C world test`. The static page uses no dependencies or build step.

- [Directory API](../docs/reference/server-directory.md): requests, signatures, leases and launcher JSON format.
- [Hosting](../docs/hosting/server-directory.md): running the service and opting a server in.
- [Feature](../docs/reference/features/server-directory.md): behavior and limits.
- [Region scaling](../docs/reference/features/region-scaling.md): placement (`GET /v1/place`) and region groups.
