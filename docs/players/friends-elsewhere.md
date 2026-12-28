# Playing with friends who are not in your home

For the player who hosts, and for friends whose join ends with "The group's server did not answer" or "This invite works only inside the
host's home".

New to all of this? [Your first time](first-time.md) starts at the download.

You do not need any of this to play on the main server (**Play online**), or when everyone is on the same home network.

## Why an invite can fail

**Host a game** starts a server on your PC, and the invite (`DSG-...`) holds the addresses of that PC. A home address works only inside
your home. Friends in other homes need an invite with an address they can reach too. The line under the invite says how far it
goes:

| The launcher says | Who can join |
|---|---|
| This invite works only inside your home | Players on your home network |
| ... and for friends who are connected to the same Tailscale (or other VPN) as you | Those, and friends on the same VPN |
| This invite works from anywhere for friends who have the game on Steam | Everyone with the Steam version, and everyone in your home |
| This invite works from anywhere | Everyone you send it to |

Send a **new** invite after each change below. An old one keeps the old addresses.

None of this is remote play: each of you runs your own copy of the game, and nobody sees or controls anybody's screen.

## You all have the game on Steam: nothing to do

1. In **Play**, **Host a game**, leave **Friends can join through Steam** ticked. It is on from the start.
2. **Copy** the invite, send it, and choose **Start the game** (in a shared story: **Start the shared story**).
3. Your friends choose **Join a friend** and paste it. When your PC cannot be reached at its address, their launcher looks for you through Steam.

Steam has to be running on every PC, each with an account that has the game. You need not be friends on Steam. There is nothing to install, no router and no VPN.

Good to know:

- The invite then names your Steam account. Clear the box if you do not want that, and use one of the ways below.
- While you host, Steam shows you as playing, also when only the launcher is open. That ends two minutes after you close it.
- When you start your game while friends are already playing, their connection pauses for some seconds and comes back by itself.
- It works with the Steam version only. A friend with the Epic or Xbox version needs one of the ways below; the others can still come in through Steam.

## Way 1: your router (nothing to install)

1. In **Play**, **Host a game**, tick **My friends are not at my home: open my router's port while I host**.
2. Wait until the line under the invite says **This invite works from anywhere**.
3. **Copy** the invite and send it. Start the game.

This way is new and has not been proven with many routers yet. The launcher closes the port again when you close it. If it says that your router did not open the way, the router does not allow
it, or your internet provider shares one address between several homes. Use way 2.

## Way 2: Tailscale (free, works with almost every connection)

[Tailscale](https://tailscale.com) is a private network between PCs you choose. OpenStrand is not connected with it.

1. You and each friend install Tailscale and sign in, each with an account of their own.
2. The host opens [Tailscale's list of machines](https://login.tailscale.com/admin/machines), chooses **Share** in the menu beside their PC,
   then **Copy invite link** and **Copy share link**, and sends the friend that link. A link is for one friend, unless **Reusable link** is
   on. Each friend opens it in their browser and accepts.
3. With Tailscale connected on every PC, the host opens **Host a game** again, copies the invite and sends it.

Radmin VPN, ZeroTier and others do the same: everyone joins the same network there, then the host sends a new invite.

A VPN also encrypts what is sent between you, which way 1 does not ([Is OpenStrand safe?](safety.md)).

## Way 3: forward the port yourself

In your router's settings, forward port `49100` (TCP and UDP) to your PC. Then send friends the invite **and** your internet address
(your router's status page shows it). They paste both into **Join a friend**, with a space between them:

```text
DSG-XXXXX-XXXXX-XXXXX 203.0.113.5
```

## It still does not work

- The host's game must be running. The server starts with it.
- **Windows Firewall on the host's PC** must allow `openstrand-server` on private and public networks. Windows asks at the first start; if
  you chose Cancel then, allow it under **Windows Security**, **Firewall & network protection**, **Allow an app through firewall**.
- Everyone needs the same version of OpenStrand. **More**, **About and help** shows it.
- A server that is always there, without anybody's PC: [a rented server](../hosting/rented-server.md).
