# Codeplug Studio

[![CI](https://github.com/hardenedpenguin/CodeplugStudio/actions/workflows/ci.yml/badge.svg)](https://github.com/hardenedpenguin/CodeplugStudio/actions/workflows/ci.yml)
![GitHub total downloads](https://img.shields.io/github/downloads/hardenedpenguin/CodeplugStudio/total?style=flat-square)
![Release](https://img.shields.io/github/v/release/hardenedpenguin/CodeplugStudio?style=flat-square)
[![APT repository](https://img.shields.io/badge/apt-hardenedpenguin.github.io-blue?logo=github)](https://hardenedpenguin.github.io/hardenedpenguin-apt/)
![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)

Linux **Codeplug Studio** — one native GTK application for programming multiple
ham radio families, starting with:

**GitHub topics:** [`ham-radio`](https://github.com/topics/ham-radio) ·
[`amateur-radio`](https://github.com/topics/amateur-radio) ·
[`codeplug`](https://github.com/topics/codeplug) ·
[`dmr`](https://github.com/topics/dmr) ·
[`radio-programming`](https://github.com/topics/radio-programming) ·
[`gtk4`](https://github.com/topics/gtk4) ·
[`libadwaita`](https://github.com/topics/libadwaita) ·
[`linux`](https://github.com/topics/linux) ·
[`anytone`](https://github.com/topics/anytone) ·
[`tyt`](https://github.com/topics/tyt) ·
[`retevis`](https://github.com/topics/retevis) ·
[`nicfw`](https://github.com/topics/nicfw) ·
[`cps`](https://github.com/topics/cps)

| Backend | Radios | Backup format |
|---------|--------|----------------|
| **anytone** | Anytone D878UV / D878UV II / D578UV / D868UVE / D168UV, BTECH DMR-6X2UV | `.atcp` |
| **nicfw** | TIDRADIO TD-H3 (nicFW) | `.h3cp` |
| **tyt** | TYT MD-UV380/390, MD-380/390, MD-2017 / Retevis | `.tytcp` / `.rdt` |
| **radioddity** | Radioddity GD-77, Baofeng RD-5R(+) | `.rdcp` |
| **opengd77** | OpenGD77 / OpenUV380 (GD-77, RD-5R, MD-UV380, …) | `.ogdcp` |
| **dm32uv** | Baofeng DM-32UV | `.d32cp` |
| **gd73** | Radioddity GD-73 | `.g73cp` |
| **dr1801uv** | Baofeng / BTECH DR-1801UV | `.d18cp` |

More firmwares will plug in as backends become available.

## Status

**Both radio cores are live.** GTK has Open/Save/Read/Write plus capability pages:
Channels (both; AnyTone DMR refs + CC/TS), Settings & Band plans (nicFW), Contacts,
Zones, Radio IDs, Scan lists, RX groups, and schema-backed Optional settings
(APRS/GPS/Boot/…). Debian packages and GitHub CI are live at
[hardenedpenguin/CodeplugStudio](https://github.com/hardenedpenguin/CodeplugStudio).
Migrated from:

- [AnyTone_CPS](https://github.com/hardenedpenguin/AnyTone_CPS)
- [NicFW_CPS](https://github.com/hardenedpenguin/NicFW_CPS)

Target UI: **GTK4 + libadwaita** (not WebKit). Optional HTTP API may remain for
automation; the desktop app is native widgets.

## Layout

```
common/           Shared shell: serial helpers, session, util, cJSON
backends/
  anytone/        Anytone program-mode + ATCP + schemas
  nicfw/          nicFW EEPROM + H3CP + JSON
ui/
  gtk/            Native GTK4 frontend
packaging/        .desktop, icons
udev/             Combined USB rules
docs/             Architecture and backend guide
third_party/      Vendored dependencies
```

## Design

- **One binary**, many radio backends behind a common plugin interface.
- **Capability-driven UI** — only show Channels / Zones / APRS / Band plans / …
  when the active backend supports them.
- **Native backup formats** stay first-class (`.atcp`, `.h3cp`); open/save picks
  the right adapter by magic, extension, or USB probe.
- **Write safety** is per-backend (e.g. nicFW power-table guard, Anytone CPS map
  checks).

See [docs/architecture.md](docs/architecture.md) for design layers.
See [docs/STATUS.md](docs/STATUS.md) for **what’s done and what’s next** (keep that file updated).

## Install

### Debian (.deb) — latest release

From [Releases](https://github.com/hardenedpenguin/CodeplugStudio/releases):

```bash
wget https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.0.2/codeplug-studio_0.0.2-1_amd64.deb
sudo apt install ./codeplug-studio_0.0.2-1_amd64.deb
```

Transitional metapackages (depend on `codeplug-studio`; same release):

- [anytone_0.0.2-1_all.deb](https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.0.2/anytone_0.0.2-1_all.deb)
- [nicfw_0.0.2-1_all.deb](https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.0.2/nicfw_0.0.2-1_all.deb)

Verify checksums: [SHA256SUMS](https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.0.2/SHA256SUMS).

### Hardened Penguin APT

```bash
curl -fsSLO https://hardenedpenguin.github.io/hardenedpenguin-apt/pool/main/h/hardenedpenguin-archive-keyring/hardenedpenguin-archive-keyring_1.2_all.deb
sudo apt install ./hardenedpenguin-archive-keyring_1.2_all.deb
sudo apt update
sudo apt install codeplug-studio
```

## Build

```bash
cd /home/repos/CodeplugStudio
sudo apt install build-essential pkg-config libgtk-4-dev libadwaita-1-dev
make
./codeplug-studio backends
./codeplug-studio detect
./codeplug-studio dump -o backup.h3cp          # nicFW
./codeplug-studio dump -o backup.atcp          # AnyTone
./codeplug-studio export -i backup.h3cp -o nicfw.json
./codeplug-studio export -i backup.atcp -o anytone.json
./codeplug-studio restore -i backup.h3cp       # refuses blank PA tables unless --force
./codeplug-studio restore -i backup.atcp       # refuses model mismatch unless --force
./codeplug-studio ui
```

Needs `libgtk-4-dev` and `libadwaita-1-dev` for the desktop UI. Without them,
the CLI still builds; `ui` reports that GTK was not linked.

### Debian package

```bash
sudo apt install debhelper fakeroot lintian pkg-config libgtk-4-dev libadwaita-1-dev
make lint   # builds .deb under .. and runs lintian
```

Produces `codeplug-studio`, plus transitional `anytone` and `nicfw` metapackages
that depend on `codeplug-studio`.

## License

GPL-3.0-or-later (same as the existing CPS tools).
