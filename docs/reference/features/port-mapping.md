# Router port mapping

How the launcher opens the group server's port on the host's home router and closes it again. Engineering reference.
Paths are relative to the repository root. The host's view: [Hosting from the launcher](../../hosting/group-server.md#hosting-from-the-launcher).
Status: [STATUS.md](../../../STATUS.md#port-mapping).

- [What the launcher does](#what-the-launcher-does)
- [Settings](#settings)
- [Protocols](#protocols)
- [Lifetime of a mapping](#lifetime-of-a-mapping)
- [What is sent](#what-is-sent)
- [Limits](#limits)
- [Code and tests](#code-and-tests)

## What the launcher does

When **My friends are not at my home: open my router's port while I host** is ticked on **Play** → **Host a game** (the same
setting as **Open my router's port while hosting** on **Settings**), the launcher asks the router as soon as that page opens
or the box is ticked, so that the invite shown there already has the internet address in it. If the server later gets another
port, the first mapping is removed and the new one made. Then:

1. A background job looks for a router that maps ports: PCP and NAT-PMP at the default gateway, then UPnP IGD over SSDP.
   The launcher window never waits for the network.
2. The server's port (the host port + 100 (`49100` by default), see [`worldPort`](../../../launcher/core.h)) is mapped for TCP and for UDP, to the
   same external number, to this PC's address on the way to the router.
3. The launcher tells the player which method worked and the router's internet address, and adds that address to the
   group invite as a last route (kind internet). The LAN and Tailscale routes stay first, so a friend in the same home
   still connects locally. The line under the invite says how far it reaches: from anywhere, over a VPN, or only inside
   the home (`launcher/reach.h`).
4. When no router answers, or it refuses, the launcher says so and the player uses Tailscale or forwards the port
   by hand ([Friends who are not in your home](../../players/friends-elsewhere.md)). Nothing else changes.

A router that maps the port but whose internet address is private or in the provider-shared range `100.64.0.0/10`
(carrier-grade NAT) cannot be reached from outside; the launcher says so and does not add the address to the invite.

## Settings

`launcher.ini`, section `[launcher]`; a checkbox on **Settings**.

| Key | Default | Meaning |
|---|---|---|
| `port_mapping` | `0` | Open the server's port on the router while hosting. Off: no packet is sent to the router. |

A launcher started for a lab copy (`--dev-direct`) or with `--prepare-only` never maps a port.

## Protocols

| Order | Protocol | Port | Notes |
|---|---|---|---|
| 1 | PCP (RFC 6887) | UDP 5351 at the default gateway | `MAP` request with a random nonce; the answer gives the external address. |
| 2 | NAT-PMP (RFC 6886) | UDP 5351 at the default gateway | External address request, then one mapping request per protocol. |
| 3 | UPnP IGD | SSDP search on each home adapter, then HTTP to the router | `WANIPConnection` (else `WANPPPConnection`): `GetExternalIPAddress`, `AddPortMapping`, `DeletePortMapping`. |

- A request is sent twice (250 ms, then 750 ms) before a router counts as silent. A router that answers PCP with
  "unsupported version" falls through to NAT-PMP at once.
- UPnP: the SSDP answer must come from the address its `LOCATION` names, on the home network. The control address of the
  service must be on the router itself. A router that refuses a lease with error 725 is asked again with lease 0
  (permanent); the state file records that, and the mapping is removed on stop like any other.
- UPnP error 718 (the port is mapped to another device) is a failure: the launcher never removes a mapping it did not make.
- A router that gives another external port than the one asked is a failure (the invite carries one port): what was
  mapped is removed again.

## Lifetime of a mapping

- **Lease:** 3600 s. The launcher renews at half the lease (the same request again) while it runs. A failed renewal is
  reported and retried after 5 minutes; the mapping then ends by itself at the end of its lease.
- **Stop:** closing the launcher, or clearing the checkbox, removes the mapping (PCP and NAT-PMP lifetime 0,
  `DeletePortMapping`). A mapping the router no longer holds counts as removed.
- **State file:** before the first mapping the launcher writes `portmap.state` in its data folder: method, router, this PC's
  address, control address, port and the PCP nonce. It is removed when the mapping is removed. At the next start the
  launcher removes what the file names, then the file; a file that does not parse (router not on the home network, port
  outside `1024..65535`) is deleted and nothing is sent.
- The server process is not stopped by closing the launcher (it exits after six idle hours, see
  [group-server.md](../../hosting/group-server.md#hosting-from-the-launcher)); after the mapping is removed, only players
  who reach it by LAN, VPN or a manual forward still can.

## What is sent

Only to the default gateway, to a router that answered the SSDP search, and to the SSDP multicast group
`239.255.255.250:1900`. Every address is checked to be a home-network address (`10/8`, `172.16/12`, `192.168/16`,
`169.254/16`) before a socket opens. The router's internet address comes from the router (`GetExternalIPAddress`, the
NAT-PMP external address answer, the PCP assigned address). No outside service is asked, including "what is my IP"
services. The mapping description is `OpenStrand`; no player name, key or server secret is sent. The launcher's
diagnostic log records the method and the result, never an address.

## Limits

- Only ports `1024..65535` (at most 15 at once) can be mapped; the core refuses any other port.
- IPv4 only. A router with IPv6 firewall pinholes (PCP, UPnP `WANIPv6FirewallControl`) is not used.
- A double NAT (a second router behind the provider's, or a mobile hotspot) maps only the first router.
- Steam friends discovery is a separate feature ([STATUS.md](../../../STATUS.md#steam-friends-discovery)).
- Not run against a real router yet; see **Code and tests**.

## Code and tests

| File | Holds |
|---|---|
| `launcher/portmap.h`, `launcher/portmap.cpp` | The portable core: addresses, SSDP, device description, SOAP, NAT-PMP and PCP packets, the state file, open, renew, close, the invite route and the player's sentence. |
| `launcher/portmap_win.h` | The Windows sockets and adapter list behind the core's `Net`. |
| `launcher/reach.h`, `launcher/reach.cpp` | How far an invite reaches, the steps for friends elsewhere, the message when nobody answers, and an internet address typed after the invite. |
| `launcher/main.cpp` | The setting, the background job, renewal, stop, cleanup at start. |
| `launcher/portmap_test.cpp` | Fake routers (UPnP, NAT-PMP, PCP, a NAT-PMP-only router, a silent network, a hostile network) with a mapping table; byte-exact packets; mutants. |
| `launcher/reach_test.cpp` | Every kind of address and invite, and what the player is told; mutants. |

```sh
make -C launcher portmap-test    # the test and 18 MUTANT_PORTMAP_* mutants, no network
```
