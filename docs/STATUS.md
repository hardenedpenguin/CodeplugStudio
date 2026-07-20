# Codeplug Studio — status & backlog

Living notes for agents and humans. **Update this file when milestones land.**

## Where we are

| Item | Path / note |
|------|-------------|
| Repo | `/home/repos/CodeplugStudio` (open this as the Cursor workspace) |
| Binary | `codeplug-studio` (local `make`) |
| Version | `0.0.1` (`common/include/cps_version.h`) |
| Upstream sources | `/home/repos/AnyTone`, `/home/repos/NicFW_CPS` |
| Remote | none yet |

## Done

- [x] Monorepo skeleton (`common/`, `backends/`, `ui/gtk`, `ui/cli`)
- [x] Backend plugin contract (`common/include/cps_backend.h`)
- [x] Shared serial + util (`cps_serial`, `cps_util`)
- [x] Backend **stubs**: `anytone`, `nicfw` (USB probe / open / close only)
- [x] CLI: `backends`, `detect`, `ui`, `version`
- [x] Minimal GTK4 + libadwaita window (lists backends, shows probe result)
- [x] Combined udev rules
- [x] Vendored cJSON, GPL-3.0 LICENSE
- [x] Architecture overview (`docs/architecture.md`)

## Next (in order)

1. [ ] **Port nicFW radio core** into `backends/nicfw/`  
   From NicFW_CPS: `protocol`, `eeprom`, `codeplug`, `settings`, `json_io`  
   Wire `read_all` / `write_all` / `import_file` / `export_file` / `identify`  
   Keep power-table write guard.

2. [ ] **CLI smoke for nicFW** — `dump` / `restore` / `export` JSON against hardware or `.h3cp`

3. [ ] **Port AnyTone radio core** into `backends/anytone/`  
   From AnyTone: `protocol`, `image`, `codeplug`, `schema*`, memmaps, schema JSON  
   Wire ATCP import/export + identify + dump/restore.

4. [ ] **GTK shell v1** — file open/save, read/write with progress, dirty flag  
   Channels editor for whichever backend is active (start with nicFW = smaller).

5. [ ] **Capability pages** — settings / band plans (nicFW); contacts / zones (Anytone)

6. [ ] **Debian packaging** + GitHub remote/CI (mirror AnyTone/NicFW release pattern)

7. [ ] **Transitional packages** — `anytone` / `nicfw` metapackages → `codeplug-studio`

8. [ ] Archive or redirect old repos once feature-parity is acceptable

## Explicitly not done

- Full DMR optional-settings UI (APRS/GPS/roaming/…) in GTK
- HTTP/WebKit UI (old apps keep that; this app is native GTK)
- Real identify/read/write on either backend (stubs return “pending” / -1)
- GitHub remote for this repo

## How to verify right now

```bash
cd /home/repos/CodeplugStudio
make
./codeplug-studio backends
./codeplug-studio detect
./codeplug-studio ui
```

## Session handoff

When stopping mid-task, add a one-line note under **Where we are** or check off items above so the next agent does not re-scaffold.
