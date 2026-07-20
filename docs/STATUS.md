# Codeplug Studio — status & backlog

Living notes for agents and humans. **Update this file when milestones land.**

## Where we are

| Item | Path / note |
|------|-------------|
| Repo | `/home/repos/CodeplugStudio` (open this as the Cursor workspace) |
| Binary | `codeplug-studio` (local `make`) |
| Version | `0.0.1` (`common/include/cps_version.h`) |
| Upstream sources | `/home/repos/AnyTone`, `/home/repos/NicFW_CPS` |
| Remote | https://github.com/hardenedpenguin/CodeplugStudio |
| Last milestone | AnyTone Radio IDs + Scan lists GTK editors |

## Done

- [x] Monorepo skeleton (`common/`, `backends/`, `ui/gtk`, `ui/cli`)
- [x] Backend plugin contract (`common/include/cps_backend.h`)
- [x] Shared serial + util (`cps_serial`, `cps_util`)
- [x] Backend stubs → full nicFW + AnyTone cores
- [x] CLI dump/restore/export/import/identify
- [x] GTK shell v1 — Open/Save/Read/Write, progress, dirty, nicFW channels
- [x] **Capability pages** — Settings + Band plans (nicFW); Contacts (edit) + Zones (list) for AnyTone
- [x] **AnyTone channels editor** via shared channel hooks
- [x] **Debian packaging** — `debian/`, `make deb` / `make lint`
- [x] **GitHub CI** — `.github/workflows/ci.yml` + `release.yml` (AnyTone/NicFW pattern)
- [x] **Transitional packages** — `anytone` / `nicfw` → `codeplug-studio`
- [x] **Zone membership editor** — `get_zone` / `put_zone` + GTK dual-list Add/Remove
- [x] **Radio IDs editor** — list/add/edit DMR radio IDs (AnyTone)
- [x] **Scan lists editor** — dual-list channel membership (AnyTone)

## Next (in order)

1. [ ] RX groups / channel pickers for radio-id & scan-list indices
2. [ ] APRS/GPS/roaming via schema optional settings (or archive old repos if parity is “good enough”)

## Explicitly not done

- Full DMR optional-settings UI (APRS/GPS/roaming/…) in GTK — schema-backed, not structured yet
- HTTP/WebKit UI (old apps keep that; this app is native GTK)
- Runtime loading of AnyTone schema JSON in the GTK shell
- RX groups editor; channel dialog pickers for radio ID / scan list / RX group
- Zone insert/reorder/delete slot management (add + edit membership only)

## How to verify right now

```bash
cd /home/repos/CodeplugStudio
make
./codeplug-studio ui
# Open .h3cp → Channels / Settings / Band plans
# Open .atcp → Channels / Contacts / Zones / Radio IDs / Scan lists
```

## Session handoff

When stopping mid-task, add a one-line note under **Where we are** or check off items above so the next agent does not re-scaffold.
