# Several servers per region

Placement of new players on the least full server of a region, and presence links between a region's servers, for
contributors and server hosts. Both are opt-in and need the [server directory](server-directory.md).

- **Placement.** `GET /v1/place?region=REGION` on the directory returns one listed server: the least full by
  places taken over capacity among those of the region (and preset) that run the asked release version, with the
  lowest server ID on a tie. The directory counts the places it gave out since each server's last heartbeat, keeps
  the server last chosen until another is 10 percentage points less full, and gives a peer asking again within 120 s
  the same server. Rules and limits are in the [directory API](../server-directory.md#placement).
- **Presence links.** A server started with `--region-group SECRET` publishes a tag of the secret in its listing
  and reads the directory's list. For every other server of its region with the same tag it adds a presence link to
  the server's relay, with a key derived from the secret and the two server IDs. Players near each other on
  different servers of the region see each other as on any [link](../../hosting/openstrand-link.md#region-group).
  Links carry presence only.
- **Limits.** The directory's counts lag a heartbeat (60 s), so placement is advisory; the server enforces its own
  capacity. Region links are added while the server runs and removed only by a restart, at most 16 links per server
  with the `--link` ones. The launcher does not call placement yet: its Public servers list is the separate
  [public servers list](../../../STATUS.md#public-servers-list) feature.

Tests run without the game: `make -C directory directory-test` (protocol, placement and group mutants),
`make -C world region-link-test` (links added while running, with mutants through `world/test_mutants.py
region_link_test.cpp`) and `make -C world directory-socket-test` (one directory and four servers: placement, links
forming, players seeing each other across two servers).
