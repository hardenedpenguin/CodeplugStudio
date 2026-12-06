# Architecture

## Goals

1. One desktop app for multiple radio firmwares.
2. Native **GTK4 + libadwaita** UI (replace WebKit + HTML).
3. Add new radios by shipping a **backend**, not forking the app.

## Layers

```
┌─────────────────────────────────────────┐
│  ui/gtk  — Adw shell, capability pages  │
└──────────────────┬──────────────────────┘
                   │ cps_session / model API
┌──────────────────▼──────────────────────┐
│  common  — detect, progress, util, JSON │
└──────────────────┬──────────────────────┘
       ┌───────────┼───────────┐
       ▼           ▼           ▼
  backends/    backends/   backends/     backends/      backends/     backends/    backends/
   anytone       nicfw        tyt        radioddity     opengd77      dm32uv       gd73
```

## Backend contract (planned)

Each backend provides:

| Hook | Purpose |
|------|---------|
| `probe` | Guess device from USB / serial |
| `open` / `close` | Session on a tty |
| `identify` | Model / FW string |
| `read_all` / `write_all` | Full codeplug with progress |
| `import_file` / `export_file` | `.atcp` / `.h3cp` / … |
| `get_model` / `put_model` | Structured edit document (JSON) |
| `write_allowed` | Backend-specific safety gate |
| `capabilities` | Bitflags for which UI pages to show |

## Capabilities (examples)

- `CPS_CAP_CHANNELS_ANALOG`
- `CPS_CAP_CHANNELS_DMR`
- `CPS_CAP_CONTACTS`
- `CPS_CAP_ZONES`
- `CPS_CAP_SCAN_LISTS`
- `CPS_CAP_APRS`
- `CPS_CAP_BAND_PLANS`
- `CPS_CAP_POWER_TABLES`
- …

## Migration sources

| Backend | Upstream repo |
|---------|----------------|
| anytone | `/home/repos/AnyTone` → hardenedpenguin/AnyTone_CPS |
| nicfw | `/home/repos/NicFW_CPS` → hardenedpenguin/NicFW_CPS |

Phase order: shared `common` + backend stubs → port radio cores → GTK shell for
detect/read/write/channels → deepen editors → transitional Debian packages.
