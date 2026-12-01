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

## Install

```sh
git clone https://github.com/KushPaffer/proxview
cd proxview
bin/install            # builds and installs the package (makepkg -fsi)
proxview bar install   # optional: the status icon in the Omarchy bar
```

The bar icon is also an Omarchy plugin of its own,
[omarchy-proxview](https://github.com/KushPaffer/omarchy-proxview):
`omarchy plugin add https://github.com/KushPaffer/omarchy-proxview --enable`
does the same as `proxview bar install` and updates with
`omarchy plugin update`.

It needs Qt 6 (base, declarative, wayland) and OpenSSH, all part of
Omarchy. It runs on any Wayland or X11 desktop; the bar icon is Omarchy's.

## Setup

1. Open ProxView and enter the server's address, then **Fetch certificate**
   and confirm the fingerprint.
2. In the Proxmox web UI, *Datacenter › Permissions › API Tokens › Add*:
   user `root@pam`, token ID `proxview`, privilege separation on. Then
   *Datacenter › Permissions › Add › API Token Permission*: path `/`, token
   `root@pam!proxview`, role `PVEAuditor`. Paste the token ID and secret.
3. Optionally turn on **Read sensors over SSH**, copy the setup block, and
   paste it once into the Proxmox shell as root (*Node › Shell*). It
   creates the user `proxview`, the script, and the key's entry, and adds
   the key rather than replacing others, so several desktops can use it.
   Running it again is harmless.

**Clusters:** ProxView lists every node of the cluster, with whether it
is online, what machine it is, its CPU and memory, and its guests. A
standalone server shows up as its one node. Guests, storage, and sensors
are those of the node at the address you enter; for another node's, enter
that node's address. The machine's model comes from the setup block's
script, so after updating ProxView, run the block once more.

## Remove

On the Proxmox server, as root:

```sh
userdel -r proxview
rm /usr/local/bin/proxview-stats
```

Then delete the API token under *Datacenter › Permissions › API Tokens*.
On the desktop: `sudo pacman -R proxview`, `rm -r ~/.config/proxview`, and
`omarchy plugin remove kushpaffer.proxview` if you added the bar icon.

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
proxview bar install       # the status icon in the Omarchy bar
echo "$SECRET" | proxview setup --host 192.168.1.10 --token-id 'root@pam!proxview' --ssh
proxview skill install     # agent skill for Claude Code
```

## Bar icon

`proxview bar install` adds an Omarchy shell plugin
(`kushpaffer.proxview`, source in `bar/`): a server icon in the bar's own
color while all is well, the theme's accent under heavy load or with a
failed service, and the urgent color when something is critical or the
server is down. A click opens a small overview like Omarchy's own popups
(CPU and temperature, memory, guests, what's wrong, every cluster node);
a right-click, or Enter in the
overview, opens ProxView. A middle click refreshes.

| Level | When |
| --- | --- |
| Busy | CPU ≥ 75 %, memory ≥ 85 %, CPU ≥ 75 °C, storage ≥ 85 % full, a failed service, a cluster node offline, or SSH unavailable |
| Critical | CPU ≥ 90 %, memory ≥ 92 %, CPU ≥ 85 °C, graphics ≥ 90 °C, storage ≥ 95 % full, the cluster without quorum |
| Down | the API can't be reached, rejects the token, or shows a changed certificate |

## Build

```sh
bin/build     # build/proxview
bin/test      # unit tests, offscreen
bin/install   # makepkg -fsi: binary, launcher entry, icon
```
