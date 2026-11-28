# deploy/vps

Deployment, systemd hardening and SSH administration scripts for running an OpenStrand server (`openstrand-server`) on a
rented Linux VPS. For server hosts and contributors.

- `deploy.sh`: builds static Linux `openstrand-server` and `vps-invite`, uploads and runs `install.sh`, prints `DSG-` invite.
- `install.sh`: idempotent server setup (`openstrand` user, `/opt/openstrand-server`, `/var/lib/openstrand-server`, `/etc/openstrand-server`,
  hardened systemd unit, `ufw`, `unattended-upgrades`, `journald`, optional `fail2ban`); takes over a server installed
  under the earlier name `coop-world`.
- `admin.sh`, `openstrand-admin.sh`: remote administration via signed owner calls on loopback.
- `vps_invite.cpp`, `test_vps.py`, `Makefile`: invite encoder and loopback verification suite.

## Build and check

```sh
make -C deploy/vps check   # build static Linux openstrand-server, check scripts, run test_vps.py on loopback
```

## Documentation

- Hosting, administration and safety review: [docs/hosting/rented-server.md](../../docs/hosting/rented-server.md)
- Verification records: [docs/verification/tools.md](../../docs/verification/tools.md#rented-linux-server)
