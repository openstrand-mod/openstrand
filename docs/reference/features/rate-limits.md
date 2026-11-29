# Account rate limits

The OpenStrand server's HTTP limits per player account and per address, for contributors and server hosts.
Settings and exact transport behavior are in [Server API](../server-api.md#transport-and-global-limits);
host configuration is in [Server rules](../../hosting/server-rules.md#presets-and-settings).

`player_rate` (20 requests/s by default) and `player_burst` (200 requests by default) bound one account's HTTP work
across all addresses and issued credentials. The front end resolves the account from a verified launcher
signature, sign-in ticket, game session or mod token before dispatch. Under `identity=none`, the account is the
name in the request. Account limits do not authenticate requests or change existing credential checks.

`new_accounts` (10 by default) and `account_window` (86400 s by default) bound player creation per socket peer
address. The world checks the cap under its lock immediately before inserting a new player. Returning players
consume no creation slots. Every creation path uses the same check, including launcher-only accounts.

Both limits answer `429` when exceeded. Loopback is exempt unless `--limit-loopback` is set. The settings are
saved with the world; counters reset on restart. The older address gate and UDP relay limits remain separate.

`make -C world rate-limits-test` runs deterministic tests of the front end and world, including concurrent
creation, policy persistence, bounded tables, clock boundaries, loopback exemptions and the corresponding mutants.
`make -C world rate-limits-socket-test` checks the built server's peer-address plumbing, refills and exemptions.
