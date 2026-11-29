# Server directory

The opt-in directory service and server publisher, for contributors. It lists reachable OpenStrand servers for
the static web page and the later launcher **Public servers** feature.

`directory/` builds a separate `openstrand-directory` program. Servers send heartbeats signed with their existing
owner identity key. The directory verifies the signature and freshness, then asks the advertised server to sign
a fresh challenge bound to that heartbeat. Only a successful answer inserts or refreshes a listing. Listings
expire after 180 s without a successful heartbeat.

The publisher is off by default. It requires an explicit directory address and owner key file, the public server
address, region and deployed version. The key must match the server's configured owner. It sends at startup and
every 60 s. Heartbeats publish name, region, rules preset, version, relay player count and connection details.

The static page reads the same versioned JSON intended for the launcher, renders host strings as text and clears
its list on fetch failure. It does not join servers. The launcher's own directory reader and ping remain the
separate `public-servers-list` task. The directory verifies HTTP control, not UDP reachability or gameplay.

- [API reference](../server-directory.md): exact signing, callbacks, bounds and launcher list schema.
- [Hosting guide](../../hosting/server-directory.md): running the service and publishing a listing.
- [Contributor README](../../../directory/README.md): focused tests and builds.
