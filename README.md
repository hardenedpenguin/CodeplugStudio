# Codeplug Studio

Linux **Codeplug Studio** — one native GTK application for programming multiple
ham radio families, starting with:

| Backend | Radios | Backup format |
|---------|--------|----------------|
| **anytone** | Anytone D878UV / D878UV II / D578UV | `.atcp` |
| **nicfw** | TIDRADIO TD-H3 (nicFW) | `.h3cp` |

More firmwares will plug in as backends become available.

## Status

**Greenfield monorepo.** Radio logic will migrate from:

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

See [docs/architecture.md](docs/architecture.md).

## Build (planned)

```bash
# Once the GTK shell and backends land:
meson setup build && meson compile -C build
# or make, TBD
./build/codeplug-studio
```

## License

GPL-3.0-or-later (same as the existing CPS tools).
