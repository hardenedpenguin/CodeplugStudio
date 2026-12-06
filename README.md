# Codeplug Studio

[![CI](https://github.com/hardenedpenguin/CodeplugStudio/actions/workflows/ci.yml/badge.svg)](https://github.com/hardenedpenguin/CodeplugStudio/actions/workflows/ci.yml)
![GitHub total downloads](https://img.shields.io/github/downloads/hardenedpenguin/CodeplugStudio/total?style=flat-square)
![Release](https://img.shields.io/github/v/release/hardenedpenguin/CodeplugStudio?style=flat-square)
[![APT repository](https://img.shields.io/badge/apt-hardenedpenguin.github.io-blue?logo=github)](https://hardenedpenguin.github.io/hardenedpenguin-apt/)
![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)

Native **GTK4 + libadwaita** app for programming multiple ham radio families
from one binary. Open/Save/Read/Write plus capability-gated editors (channels,
contacts, zones, settings, …).

| Backend | Radios | Format |
|---------|--------|--------|
| **anytone** | Anytone D878UV / D878UV II / D578UV / Plus (II) / D868UVE / D168UV, BTECH DMR-6X2UV / PRO | `.atcp` |
| **nicfw** | TIDRADIO TD-H3 (nicFW) | `.h3cp` |
| **tyt** | TYT MD-UV380/390, MD-380/390, MD-2017 / Retevis RT82; Baofeng DM-1701 / RT84 | `.tytcp` / `.rdt` |
| **radioddity** | Radioddity GD-77, Baofeng RD-5R(+) | `.rdcp` |
| **opengd77** | OpenGD77 / OpenUV380 / OpenMD9600 / OpenDM1701 | `.ogdcp` |
| **radiofoundry** | RadioFoundry firmware (openfw CPS + cps-fast) | `.rfcp` |
| **dm32uv** | Baofeng DM-32UV | `.d32cp` |
| **gd73** | Radioddity GD-73 | `.g73cp` |
| **dr1801uv** | Baofeng / BTECH DR-1801UV | `.d18cp` |
| **openrtx** | OpenRTX firmware (rtxlink) | `.rtxc` / `.orxcp` |

Full transport IDs, editor coverage, and gaps:
[docs/backends.md](docs/backends.md).

## Documentation

| Doc | Contents |
|-----|----------|
| [docs/architecture.md](docs/architecture.md) | Layers, backend contract, capabilities, write safety |
| [docs/backends.md](docs/backends.md) | Per-family radios, USB IDs, dump formats, editor status |
| [docs/STATUS.md](docs/STATUS.md) | What’s done, ordered backlog, verify steps |

## Install

### Debian (.deb) — latest release

From [Releases](https://github.com/hardenedpenguin/CodeplugStudio/releases):

```bash
<<<<<<< HEAD
wget https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.1.6/codeplug-studio_0.1.6-1_amd64.deb
sudo apt install ./codeplug-studio_0.1.6-1_amd64.deb
=======
wget https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.1.7/codeplug-studio_0.1.7-1_amd64.deb
sudo apt install ./codeplug-studio_0.1.7-1_amd64.deb
>>>>>>> 7a6906b (docs: sync README download URLs for v0.1.7)
```

Checksums: [SHA256SUMS](https://github.com/hardenedpenguin/CodeplugStudio/releases/download/v0.1.3/SHA256SUMS).

### Hardened Penguin APT

```bash
curl -fsSLO https://hardenedpenguin.github.io/hardenedpenguin-apt/pool/main/h/hardenedpenguin-archive-keyring/hardenedpenguin-archive-keyring_1.2_all.deb
sudo apt install ./hardenedpenguin-archive-keyring_1.2_all.deb
sudo apt update
sudo apt install codeplug-studio
```

## Build

```bash
sudo apt install build-essential pkg-config libgtk-4-dev libadwaita-1-dev
make
./codeplug-studio backends
./codeplug-studio detect
./codeplug-studio dump -o backup.atcp
./codeplug-studio restore -i backup.atcp
./codeplug-studio ui
```

GTK packages are required for the desktop UI; without them the CLI still builds
and `ui` reports that GTK was not linked. Install udev rules from `udev/` (or
the package) so non-root access works — see [docs/backends.md](docs/backends.md).

### Debian package

```bash
sudo apt install debhelper fakeroot lintian pkg-config libgtk-4-dev libadwaita-1-dev
make lint   # builds .deb under .. and runs lintian
```

Produces the `codeplug-studio` binary package.

## Layout

```
common/           Shared shell: serial, session, util, cJSON
backends/         Radio cores (anytone, nicfw, tyt, …)
ui/gtk            Native GTK4 frontend
ui/cli            CLI (dump / restore / export / …)
packaging/        .desktop, icons
udev/             Combined USB rules
docs/             Architecture, backends, status
```

Design summary: [docs/architecture.md](docs/architecture.md).

## License

GPL-3.0-or-later.
