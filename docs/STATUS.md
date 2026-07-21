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
| Last milestone | Capability-gated GTK tabs (nicFW vs AnyTone) |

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
- [x] **RX groups editor** — dual-list contact membership (AnyTone)
- [x] **Channel DMR pickers** — TX contact, Radio ID, Scan list, RX group
- [x] **Channel digital fields** — color code, timeslot, RX only
- [x] **Optional settings (schema)** — APRS/GPS/Boot/… section editor via JSON schema
- [x] **Capability-gated tabs** — ViewStack pages hidden when backend lacks the feature

## Next (in order)

1. [ ] Polish optional banks (roaming arrays) or archive old AnyTone/NicFW repos

## Explicitly not done

- Rich typed widgets for every optional field (generic number/string/bool editors only)
- Optional bank/array editors (roaming channels, etc.) — use JSON export for now
- HTTP/WebKit UI (old apps keep that; this app is native GTK)
- Zone insert/reorder/delete slot management (add + edit membership only)
- Admit criterion editing on channels (preserved on save)

## How to verify right now

```bash
cd /home/repos/CodeplugStudio
make
./codeplug-studio ui
# Open .h3cp → Channels / Settings / Band plans only
# Open .atcp → Channels / Settings (General/Boot/APRS/…) / Contacts / Zones / …
```

## Session handoff

When stopping mid-task, add a one-line note under **Where we are** or check off items above so the next agent does not re-scaffold.
