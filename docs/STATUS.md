# Codeplug Studio — status & backlog

Living notes for agents and humans. **Update this file when milestones land.**

Also see [architecture.md](architecture.md) and [backends.md](backends.md).

## Where we are

| Item | Path / note |
|------|-------------|
| Repo | `/home/repos/CodeplugStudio` (open this as the Cursor workspace) |
| Binary | `codeplug-studio` (local `make`) |
| Version | `0.1.3` (`common/include/cps_version.h`) |
| Upstream sources | GitHub `AnyTone_CPS` / `NicFW_CPS` (layouts also from qdmr); local checkouts optional |
| Remote | https://github.com/hardenedpenguin/CodeplugStudio |
| Last milestone | Hearham repeater import + selective I/O + dump merge tools |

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
- [x] **Transitional packages removed** — standalone `anytone` / `nicfw` metapackages dropped (use `codeplug-studio` only)
- [x] **Zone membership editor** — `get_zone` / `put_zone` + GTK dual-list Add/Remove
- [x] **Radio IDs editor** — list/add/edit DMR radio IDs (AnyTone)
- [x] **Scan lists editor** — dual-list channel membership (AnyTone)
- [x] **RX groups editor** — dual-list contact membership (AnyTone)
- [x] **Channel DMR pickers** — TX contact, Radio ID, Scan list, RX group
- [x] **Channel digital fields** — color code, timeslot, RX only
- [x] **Optional settings (schema)** — APRS/GPS/Boot/… section editor via JSON schema
- [x] **Capability-gated tabs** — ViewStack pages hidden when backend lacks the feature
- [x] **AnyTone selective I/O** — skip digital contacts on Read/Write (`CPS_IO_BASIC` / `--no-contacts`)
- [x] **TYT / OpenGD77 selective I/O** — `--no-contacts` preserves radio contact banks on restore (`write_parts`)
- [x] **Post-write verify** — CLI `restore --verify` re-reads and compares dump images
- [x] **copy-channels / copy-zones** — merge channels or zones between same-family dumps
- [x] **TYT/Retevis backend (UV380 family)** — DFU read/write, channels/contacts/zones, `.tytcp`
- [x] **TYT scan lists / RX groups / radio ID** + official `.rdt` import/export
- [x] **TYT general settings** — mic/VOX/backlight/tones/power-save/key-lock via Settings tab
- [x] **TYT boot intro lines** — intro line 1/2 on Settings tab
- [x] **TYT MD-380/390 map** — single-segment layout, 1000 ch/contacts, `.rdt` 262709
- [x] **TYT full general settings** — complete `0xB0` block on Settings tab

- [x] **GTK sidebar shell** — left nav groups (Memory / Digital / Radio) matching NicFW & AnyTone web apps; header = Open/Save/Read/Write only
- [x] **TYT zone A/B banks** — separate Channel A/B membership; correct base+ZoneExt layout
- [x] **TYT boot channel clamp** — fix out-of-range boot VFO A/B index → “Unprogrammed”
- [x] **Master-detail editors** — Channels and Zones use list + inline Apply form (AnyTone `.editor` style) for AnyTone and TYT
- [x] **TYT channel digital fields** — color code, timeslot, RX only, contact, scan list, RX group in channel editor
- [x] **Radioddity GD-77 / RD-5R** — HID (15a2:0073) program mode, `.rdcp` dump/restore, channel list/get/put
- [x] **Radioddity contacts / zones / scan / RX groups** — qdmr layouts; model-aware contact↔scan swap
- [x] **OpenGD77 / OpenUV380** — USB serial (1fc9:0094), `.ogdcp` dump/restore, channel list/get/put (both layouts)
- [x] **OpenGD77 contacts / zones / scan / RX groups** — qdmr OpenGD77Base; UV380 FLASH remap
- [x] **Baofeng DM-32UV** — serial (067b:23a3), address-map discovery, `.d32cp` dump/restore, channel list/get/put
- [x] **DM-32UV contacts / zones / scan / RX groups** — qdmr multi-block banks; contact index + inverted bitmap; RX groups store DMR IDs
- [x] **BTECH DMR-6X2UV / PRO** — Identify `D6X2UV`/`D6X2UV2` (now dedicated memmaps; see below)
- [x] **Radioddity GD-73** — C7000 USB bulk (1206:0227), `.g73cp` dump/restore, channel list/get/put
- [x] **GD-73 contacts / zones / scan / RX groups** — dense count-prefixed banks, Unicode names
- [x] **Baofeng DR-1801UV** — Auctus A6 serial (067b:23a3, shared cable ID with DM-32; identify via `BF1801`), `.d18cp` dump/restore, channels
- [x] **DR-1801UV contacts / zones / scan / RX groups** — qdmr layouts; linked-list contacts
- [x] **Dedicated D868UVE / D6X2UV / D6X2UV2 dump memmaps** — synthesized from qdmr Offsets (0x2000 ch banks / AES@0x025c…); D168UV catalog entry reuses D878UV map
- [x] **Dedicated D868 / D6X2 optional-settings JSON** — `d868uve.json` / `d6x2uv.json` / `d6x2uv2.json` (GS/APRS/extension/AES·ARC4 layouts from qdmr)

- [x] **TYT menu / button settings** — menu hang + visibility bits @`0x0020f0`, side-button actions + long-press @`0x002100`
- [x] **TYT UV380 menu extras** — GPS, recording, zone/scan/TX-mode/call-match menu bits
- [x] **TYT one-touch settings** — 6 slots @`0x002114` (type/action/contact/message)

- [x] **Master-detail contacts / radio IDs** — list + inline Apply form (same pattern as Channels/Zones)
- [x] **Master-detail for scan lists / RX groups** — list + dual-list membership + inline Apply
- [x] **Optional bank editors (roaming)** — master-detail slot list for array sections (Roaming channel / Roaming zone); Apply syncs matching bitmap enable bits; huge bitmaps stay hint-only
- [x] **Roaming zone dual-list** — name + available/members lists of roaming channels (0xff empty sentinel); packs `Roaming channel index [i]` on Apply
- [x] **Docs cleanup** — STATUS no longer assumes local `/home/repos/AnyTone` / `NicFW_CPS` checkouts
- [x] **Optional enum dropdowns** — schema decode emits enum labels + `__meta` choices; GTK uses drop-downs; encode accepts label or number
- [x] **OpenRTX backend (scaffold)** — rtxlink SLIP/CAT/FMP/DAT; `.rtxc` OBCF channels/contacts/zones; mem0 dump/flash; STM32 VCP probe
- [x] **OpenRTX multi-mem + FS + zone rebuild** — `.orxcp` archive of all NVM dumps; FMP list/read/write for `.rtxc` paths; zone put grows/shrinks membership and can append a bank
- [x] **OpenRTX channel/contact slot append** — `put_channel` / `put_contact` grow OBCF tables when writing past current counts
- [x] **Zone delete** — toolbar Delete clears selected zone slot (OpenRTX also shrinks when clearing the last bank)
- [x] **Admit criterion on channels** — `cps_channel.admit` + AnyTone dropdown (Always / Channel free / Diff CC·tone / Same CC)
- [x] **Optional 1-bit + unit labels** — schema decodes 1-bit ints as bools; `__units__` from field `brief`; GTK Yes/No + label suffixes
- [x] **GPS roaming zone editor** — DMS lat/lon + hemisphere, radius, enable, and named roaming-zone link (no WebKit map)
- [x] **OpenRTX channel digital editor** — FM/DMR/M17 + power; CC/TS/RX-only/contact; scan-list & RX-group index spins (OBCF has no membership banks)
- [x] **Zone drag-reorder** — drag a zone row onto another to swap slots (alongside Move up/down)
- [x] **Channel drag-reorder** — same drag-to-swap pattern on the channel list
- [x] **Contact move / drag-reorder** — Move up/down + drag-to-swap via list+put (no get_contact)
- [x] **Scan / RX-group / radio-ID reorder** — Move up/down + drag-to-swap on all three master lists
- [x] **OpenRTX M17 fields** — channel CAN/mode/encr/GPS; contact DMR↔M17 mode with base-40 callsign encode/decode
- [x] **OpenRTX header + channel geo** — Settings edits OBCF author/description; channels edit descr + lat/lon/alt
- [x] **RadioFoundry backend** — open-firmware CPS on `1fc9:0094` (USB product split from OpenGD77); `.rfcp`; channels/contacts/zones/scan/RX groups/radio ID; save-reboot on write
- [x] **RadioFoundry cps-fast** — debug-link CODEPLUG (`0x1C`): 4 KB LZ4 blocks, CRC-32 delta read/write, staged commit when available; openfw CPS fallback
- [x] **D578UV Plus / II first-class** — catalog alias `D578UV2` reuses D578UV CPS map (same as vendor CPS / qdmr); no longer framed as missing schema
- [x] **qdmr radio-alias coverage** — TYT/Baofeng DM-1701 + Retevis aliases documented; OpenGD77 display covers OpenMD9600 / OpenDM1701 family
- [x] **AnyTone callsign DB** — load radioid.net `users.json`, encode D868/D878UV2 layouts, write via CLI `callsign-db` / GTK Callsigns
- [x] **Callsign DB capacity + country filter** — preflight reports loaded/filtered/write vs radio max; `--country` / GTK country field (aliases: usa, germany, …)
- [x] **TYT / OpenGD77 / RadioFoundry / DM-32UV callsign DB** — shared prepare path; TyT DFU @`0x200000`; OpenFW FLASH 6-bit pack (GD77/`0x30000`, UV380/`0x50000`); DM-32UV @`0x278000` write-as-addr
- [x] **radioid.net fetch + XDG cache** — `~/.local/share/codeplug-studio/users.json`; CLI `--fetch` / `--fetch-only`; GTK cache/download/browse; libcurl with curl/wget fallback
- [x] **Talkgroup import** — BrandMeister JSON + CSV → group contacts; CLI `import-tg`; GTK Contacts “Import talkgroups”
- [x] **copy-contacts** — copy contacts between same-family dumps (`copy-contacts -i SRC -o DST`)
- [x] **Radioddity GD-77 callsign DB** — HID banks 3/4, `ID-V001` header, max 10920 entries
- [x] **Nearby repeater import** — Hearham.com directory; lat/lon or Maidenhead grid + radius/band/mode filters; GTK Channels “Import repeaters…” + CLI `import-repeaters`
- [x] **copy-scan-lists / copy-rx-groups** — merge scan lists or RX groups between same-family dumps
- [x] **GTK Write + verify** — optional post-write read-back compare (same idea as CLI `--verify`)
- [x] **Selective restore across contact backends** — `--no-contacts` / `write_parts` on AnyTone, TYT, OpenGD77, RadioFoundry, Radioddity, DM-32UV, GD-73, DR-1801UV
- [x] **AnyTone APRS unit labels** — clearer ×ms/×s/Hz suffixes on optional APRS timing/frequency fields
- [x] **nicFW settings extras** — PTT/battery/S-meter/AF/dimmer/PIN/dual-watch and related toggles on Settings
- [x] **nicFW scan presets + group labels** — Bands notebook for scan presets; Settings group-label rows; RX/TX split, deviation, scan_*, gamma, PIN scalars
- [x] **AnyTone APRS UX** — MHz editors for BCD freqs; combined path + char symbol; filter Call-SSID bank labels; grouped FM/DMR/path/position sections
- [x] **Roaming bitmap clear-on-empty** — `sync_roaming_bitmap` clears bits when channel/zone slots are wiped
- [x] **nicFW VFO state + calibration** — VFO A/B mode/group/channel CSV; xtal + PA watts/settings; remaining DTMF/IF/squelch scalars

## Next (in order)

1. RepeaterBook provider (API token) if Hearham coverage is insufficient
2. nicFW / OpenRTX polish only as real gaps appear (Hearham covers nearby import; VFO/cal shipped)

## Deferred / needs credentials

- RepeaterBook (API token) — keep Hearham as default nearby source until coverage is a problem

## Radio roadmap notes

- QDMR has **no JSON schemas**; layouts are C++ `*_codeplug.cc`. Editcp has reusable `codeplugs.json` for TYT.
- New backends: pure C under `backends/<id>/`, register in `cps_backends.c` — do **not** link Qt/libqdmr.
- Contact-capable backends support **selective I/O** (`write_parts`, `CPS_IO_*`) so digital contacts can be skipped on restore (`--no-contacts`): AnyTone, TYT, OpenGD77, RadioFoundry, Radioddity, DM-32UV, GD-73, DR-1801UV.
- TYT/Retevis uses STM32 **DFU** (`0483:df11`); put radio in program/DFU mode before Read/Write.
- Radioddity uses USB **HID** (`15a2:0073`); stock CPS cable, no DFU. OpenGD77 / RadioFoundry share serial `1fc9:0094`; probe splits on USB product string.
- RadioFoundry uses the open-firmware CPS image (qdmr UV380); Read/Write prefer cps-fast when the radio supports it.
- DM-32UV uses Prolific serial `067b:23a3` with obfuscated phys→virt block map (probe `+0xFFF` ID byte).
- GD-73 uses C7000 USB bulk `1206:0227`, fixed 0x35-byte blocks, contiguous 0x22014 image.
- DR-1801UV uses Auctus A6 framed serial on the same Prolific `067b:23a3` cable as DM-32UV; autodetection relies on identify (`BF1801` vs DM-32 `PSEARCH`).
- OpenRTX OBCF channels carry scan/RX **indices only**; there are no membership banks in the format. GTK edits the indices via spins. Revisit if/when OBCF adds list tables.

## Explicitly not done

- GPS roaming zone map canvas (DMS + zone-link editor ships; no WebKit/map tile UI)
- HTTP/WebKit UI (old apps keep that; this app is native GTK)
- OpenRTX scan-list / RX-group membership banks (OBCF has channel indices only; blocked until upstream adds list tables)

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
