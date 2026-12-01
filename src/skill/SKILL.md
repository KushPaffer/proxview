---
name: proxview
description: Read the user's Proxmox homelab server with the proxview command — CPU, memory, temperatures, graphics load, storage, VMs and containers, and systemd services. Use when asked how the Proxmox server, homelab, a VM, or a container is doing, or whether something on it is down.
---

# proxview

`proxview` reads the Proxmox server the user connected in the ProxView app.
It only reads; it cannot start, stop, or change anything. Every command takes
`--json`, exits 0 on success and 1 on failure, and prints errors on stderr.

- `proxview status --json` — node, PVE and kernel version, uptime, CPU %,
  load, memory, swap, root disk, CPU temperature, GPU, network rate,
  storages, guest counts, failed services, and `health` (`level` is ok, busy,
  critical, down, or setup, with `reasons`). When the server is down it still
  prints the JSON with `online: false`, and exits 1.
- `proxview guests --json` — every VM (`qemu`) and container (`lxc`) with
  status, CPU %, memory, disk, and uptime.
- `proxview services --json` — running and failed systemd services on the
  host (needs the SSH key; failed ones come first).
- `proxview server-script` — the block the user pastes into the Proxmox
  shell to allow the read-only SSH key. Show it to the user; don't run it.

`proxview open` (or just `proxview`) opens the window. The token secret lives
in `~/.config/proxview/config.json`; never print or read it out.
