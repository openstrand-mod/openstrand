# deploy/vps

Deployment, systemd hardening and SSH administration scripts for running an OpenStrand server (`coop-world`) on a
rented Linux VPS. For server hosts and contributors.

- `deploy.sh`: builds static Linux `coop-world` and `vps-invite`, uploads and runs `install.sh`, prints `DSG-` invite.
- `install.sh`: idempotent server setup (`coopworld` user, `/opt/coop-world`, `/var/lib/coop-world`, `/etc/coop-world`,
  hardened systemd unit, `ufw`, `unattended-upgrades`, `journald`, optional `fail2ban`).
- `admin.sh`, `coop-admin.sh`: remote administration via signed owner calls on loopback.
- `vps_invite.cpp`, `test_vps.py`, `Makefile`: invite encoder and loopback verification suite.

## Build and check

```sh
make -C deploy/vps check   # build static Linux coop-world, check scripts, run test_vps.py on loopback
```

## Documentation

- Hosting, administration and safety review: [docs/hosting/rented-server.md](../../docs/hosting/rented-server.md)
- Verification records: [docs/verification/tools.md](../../docs/verification/tools.md#rented-linux-server)
