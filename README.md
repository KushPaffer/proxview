# ProxView

Your Proxmox server at a glance: CPU, memory, temperatures, graphics load,
network, storage, every VM and container, and the host's services, in one
window that follows the Omarchy theme and language. A small server icon in
the Omarchy bar turns amber under heavy load and red when something is
critical or the server is down, and shows the numbers when you hover it.

![ProxView showing a Proxmox node with three running guests](screenshot.png)

## How it reads the server

ProxView only reads. Nothing is installed on the server as a service, and no
port is opened.

- **Proxmox API** (HTTPS, port 8006) with an API token that has the
  `PVEAuditor` role: node load, memory, disks, storages, VMs, and containers.
  Proxmox signs its own certificate, so ProxView pins the certificate's
  SHA-256 fingerprint, which you confirm once against
  *Node › System › Certificates*. A changed certificate stops it before the
  token is sent.
- **SSH** (optional) for what the API doesn't report: temperatures, fans,
  graphics load and VRAM, and running or failed systemd services. ProxView
  logs in as its own unprivileged user `proxview`, which has no password and
  whose key is restricted (`restrict,command=…`) to one read-only script,
  `/usr/local/bin/proxview-stats`. The host key is pinned on first contact,
  and one shared connection carries the polls.

The token secret and the SSH key live in `~/.config/proxview/`, readable
only by you.

## Setup

1. Open ProxView and enter the server's address, then **Fetch certificate**
   and confirm the fingerprint.
2. In the Proxmox web UI, *Datacenter › Permissions › API Tokens › Add*:
   user `root@pam`, token ID `proxview`, privilege separation on. Then
   *Datacenter › Permissions › Add › API Token Permission*: path `/`, token
   `root@pam!proxview`, role `PVEAuditor`. Paste the token ID and secret.
3. Optionally turn on **Read sensors over SSH**, copy the setup block, and
   paste it once into the Proxmox shell as root.

## Shortcuts

| Key | Action |
| --- | --- |
| Space, R | Refresh now |
| S | Connection settings |
| G | Show only running guests |
| ? | Show or hide shortcuts |
| Esc | Close the overlay or settings |
| Q | Quit |

## Command line

Every command takes `--json`, exits 0 or 1, and prints errors on stderr.

```sh
proxview status            # load, temperatures, guests, health
proxview guests            # VMs and containers
proxview services          # running and failed services (SSH)
proxview server-script     # the block for the Proxmox shell
echo "$SECRET" | proxview setup --host 192.168.1.10 --token-id 'root@pam!proxview' --ssh
proxview skill install     # agent skill for Claude Code
```

## Bar widget

`bar/` is an Omarchy shell plugin (`kushpaffer.proxview`). The package
installs it to `/usr/share/proxview/bar`; copy it to
`~/.config/omarchy/plugins/proxview` and add it with
`omarchy bar put kushpaffer.proxview`.

## Build

```sh
bin/build     # build/proxview
bin/test      # unit tests, offscreen
bin/install   # makepkg -fsi: binary, launcher entry, icon
```
