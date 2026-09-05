# 🔄 Popcorn Hour Autostart & Service Management Guide

This document explains how service autostart works on the Popcorn Hour (Syabas / Cloud Media NMT architecture), why `/share/start_app.sh` does not run on bare boot by default, and how `pch-toolkit` achieves **100% persistent, automatic startup** on every boot.

---

## 🧐 The Boot Mystery: Why doesn't `/share/start_app.sh` run on boot?

Many users assume that placing a script named `start_app.sh` on the root of a USB flash drive will cause Linux to execute it automatically when the device powers on.

### The Technical Reality:
1. **Stock Firmware Isolation:** On factory Syabas firmware (`02-02`, `02-04`, `03-04`, `03-05`), the Linux initialization sequence (`/etc/init.d/rcS`) mounts storage partitions under `/opt/sybhttpd/localhost.drives/` (symlinked to `/share`), but **it does not scan or execute arbitrary scripts from storage roots**.
2. **Security & Stability:** Running unvetted scripts directly from USB on cold boot was deliberately omitted by Syabas engineering to prevent accidental bricks or bootloops.

---

## 🏛️ The Official Solution: Syabas NMT Application Architecture

The Popcorn Hour *does* have an official, built-in daemon management system: **The NMT (Networked Media Tank) Application Loader**.

Whenever the Popcorn Hour finishes booting and initializes NMT services (FTP, Samba, BitTorrent), it scans the `/share/Apps` directory for registered applications.

### How Syabas Discovers & Starts Applications:
Each application resides in its own folder inside `/share/Apps/` (for example, `/share/Apps/pch-toolkit/`) and must contain two files:

1. **`appinfo.json`** — The Manifest:
   ```json
   {
       appinfo_format="1",
       name="pch-toolkit",
       version="1.0.6",
       enabled="1",
       daemon_script="daemon.sh"
   }
   ```
   * When `enabled="1"`, the Syabas firmware marks the service as active.
2. **`daemon.sh`** — The Service Controller:
   * A standard POSIX shell script supporting `start`, `stop`, `restart`, and `status`.
   * On boot, the Syabas NMT subsystem automatically invokes:
     ```bash
     /share/Apps/<app-name>/daemon.sh start
     ```

---

## 🚀 How `pch-toolkit` Implements Native Auto-Start

`pch-toolkit` integrates natively into this Syabas application ecosystem:

```
/share/
├── start_app.sh                       <-- Complete environment bootstrapper
├── dropbear/                          <-- Static Dropbear SSH & host keys
│   └── sbin/dropbear
├── Apps/
│   └── pch-toolkit/                   <-- Native Syabas NMT Application
│       ├── appinfo.json               <-- Autostart manifest (enabled="1")
│       └── daemon.sh                  <-- NMT lifecycle manager
```

### Self-Registering on First Run:
When `start_app.sh` is triggered the first time, it automatically creates `/share/Apps/pch-toolkit/` with `appinfo.json` and `daemon.sh`. 

From that moment forward, **you never need to manually start the tools again**. On every subsequent cold boot or reboot, the Syabas NMT daemon loader will launch your Dropbear SSH and Web Remote automatically.

---

## ⚡ First-Time Bootstrap: The 1-Time Kickstart

Because stock firmware requires a one-time trigger to register the NMT application, pick whichever method suits your setup:

### Method A: The 1-Line Installer (Recommended)
Our installer handles the one-time trigger automatically over the local network:
* **Windows (PowerShell):**
  ```powershell
  irm https://raw.githubusercontent.com/sdoolman/pch-toolkit/main/bootstrap/install.ps1 | iex
  ```
* **macOS / Linux (Bash):**
  ```bash
  curl -sSL https://raw.githubusercontent.com/sdoolman/pch-toolkit/main/bootstrap/install.sh | bash
  ```

### Method B: Manual 1-Time Telnet Trigger
If you copied the files to your USB drive manually:
1. Open a terminal on your computer and connect to the factory rescue shell:
   ```bash
   telnet <YOUR_PCH_IP>
   ```
2. Run the bootstrapper:
   ```bash
   sh /share/start_app.sh
   ```
3. That's it! The script registers `/share/Apps/pch-toolkit/`. You can now close Telnet and use modern SSH (`ssh root@<YOUR_PCH_IP>`).

---

## 🥊 The OpenSSH Conflict (Why We Purge `/share/Apps/openssh`)

If your Popcorn Hour previously had the Community Software Installer (CSI) or an old NMT package installed, you may have an old `openssh-server` sitting inside `/share/Apps/openssh`.

### Why You Should NOT Use Legacy OpenSSH:

| Issue | Legacy OpenSSH (`/share/Apps/openssh`) | Modern Dropbear (`pch-toolkit`) |
| :--- | :--- | :--- |
| **RAM Footprint** | **15 – 20 MB** (heavy privilege-separated processes). | **~1.5 MB** total (leaves all RAM for video decoding). |
| **Out-Of-Memory Crashes** | **High Risk.** The box only has ~35 MB free RAM. OpenSSH frequently causes the Linux kernel to kill `dvdplayer`. | **Zero Risk.** Ultra-lightweight footprint. |
| **Port 22 Collision** | Competes with Dropbear for Port 22, causing connections to fail. | Takes clean ownership of Port 22. |
| **Shared Libraries** | Fragile dynamic linking against older glibc. Fails if paths drift. | **100% Statically linked (musl).** Cannot break. |
| **Connection Speed** | Takes 2–4 seconds of 100% CPU on the 500MHz MIPS core just to negotiate TLS. | Connects in under 0.2 seconds. |

### How `pch-toolkit` Resolves It:
`start_app.sh` automatically checks for `/share/Apps/openssh` and cleans it up so there are no port conflicts or wasted memory.

---

## 🎛️ Controlling Services Manually

Once installed, you can manage the `pch-toolkit` services via SSH just like any modern Linux service:

```bash
# Check service status (Dropbear, Web Remote, Stremio)
/share/Apps/pch-toolkit/daemon.sh status

# Stop all services
/share/Apps/pch-toolkit/daemon.sh stop

# Start all services
/share/Apps/pch-toolkit/daemon.sh start

# Restart all services
/share/Apps/pch-toolkit/daemon.sh restart
```
