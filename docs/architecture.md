# Architecture

## Goals

1. One desktop app for multiple radio firmwares.
2. Native **GTK4 + libadwaita** UI (not WebKit).
3. Add new radios by shipping a **backend**, not forking the app.

## Layers

```
┌─────────────────────────────────────────┐
│  ui/gtk  — Adw shell, capability pages  │
│  ui/cli  — dump / restore / export / …  │
└──────────────────┬──────────────────────┘
                   │ cps_session / model API
┌──────────────────▼──────────────────────┐
│  common  — detect, serial, util, JSON   │
└──────────────────┬──────────────────────┘
                   │ cps_backend hooks
       ┌───────────┼───────────┬──────────┐
       ▼           ▼           ▼          ▼
  anytone       nicfw         tyt    radioddity
  opengd77   radiofoundry   dm32uv    gd73
  dr1801uv     openrtx
```

Contract: [`common/include/cps_backend.h`](../common/include/cps_backend.h).
Backend inventory: [backends.md](backends.md).

## Backend contract

Each backend implements the hooks it needs (unimplemented hooks may be `NULL`):

| Hook | Purpose |
|------|---------|
| `probe` | Guess device from USB / serial |
| `open` / `close` | Session on a device path |
| `identify` | Model / FW string |
| `read_all` / `write_all` | Full codeplug with progress |
| `read_parts` / `write_parts` | Selective I/O (`CPS_IO_*`; AnyTone read/write, TYT/OpenGD77 write) |
| `import_file` / `export_file` | Native dump formats (`.atcp`, `.h3cp`, …) |
| `get_model` / `put_model` | Structured JSON document |
| Channel / zone / contact / … getters-setters | Capability editors |
| `write_allowed` | Backend-specific safety gate |
| `capabilities` | Bitflags for which UI pages to show |

## Capabilities

Defined in `cps_backend.h`:

| Flag | UI / meaning |
|------|----------------|
| `CPS_CAP_CHANNELS_ANALOG` | Analog channel editor |
| `CPS_CAP_CHANNELS_DMR` | DMR channel fields / pickers |
| `CPS_CAP_CONTACTS` | Digital contacts |
| `CPS_CAP_ZONES` | Zones |
| `CPS_CAP_SCAN_LISTS` | Scan lists |
| `CPS_CAP_RADIO_IDS` | Radio IDs |
| `CPS_CAP_RX_GROUPS` | RX groups |
| `CPS_CAP_APRS` | APRS-related optional settings |
| `CPS_CAP_BAND_PLANS` | Band plans (nicFW) |
| `CPS_CAP_POWER_TABLES` | Power tables (nicFW) |
| `CPS_CAP_SETTINGS` | Settings / optional schema pages |

The GTK shell hides ViewStack pages when the active backend lacks the flag.

## Write safety

- **nicFW** — refuses blank PA / power tables unless `--force`.
- **AnyTone** — refuses model mismatch on restore unless `--force`.
- Other backends follow their own dump/restore checks; prefer dump → edit →
  restore over blind writes.

## Migration sources

| Backend | Historical upstream |
|---------|---------------------|
| anytone | [AnyTone_CPS](https://github.com/hardenedpenguin/AnyTone_CPS) |
| nicfw | [NicFW_CPS](https://github.com/hardenedpenguin/NicFW_CPS) |

Those apps keep their WebKit UIs; this project is the shared native successor.
