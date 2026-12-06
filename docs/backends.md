# Backends

Each radio family lives under `backends/<id>/` and registers in
`common/src/cps_backends.c`. Do **not** link Qt/libqdmr — layouts are ported to
pure C (qdMR uses C++ `*_codeplug.cc`; Editcp `codeplugs.json` is a useful TYT
reference).

## Supported

| ID | Radios | Transport | Dump | Editors today |
|----|--------|-----------|------|---------------|
| `anytone` | Anytone D878UV / D878UV II / D578UV / Plus (II) / D868UVE / D168UV, BTECH DMR-6X2UV / PRO | Serial program mode | `.atcp` | Channels, contacts, zones, radio IDs, scan, RX groups, schema settings |
| `nicfw` | TIDRADIO TD-H3 (nicFW) | Serial | `.h3cp` | Channels, settings (splits/scan/PIN/group labels/VFO state/cal), band plans + scan presets |
| `tyt` | TYT MD-UV380/390, MD-380/390, MD-2017 / RT82; Baofeng DM-1701 / RT84 | STM32 DFU `0483:df11` | `.tytcp` / `.rdt` | Channels, contacts, zones, scan, RX groups, radio ID, settings |
| `radioddity` | Radioddity GD-77, Baofeng RD-5R(+) | USB HID `15a2:0073` | `.rdcp` | Channels, contacts, zones, scan, RX groups |
| `opengd77` | OpenGD77 / OpenUV380 / OpenMD9600 / OpenDM1701 | USB serial `1fc9:0094` (non-RadioFoundry) | `.ogdcp` | Channels, contacts, zones, scan, RX groups, radio ID |
| `radiofoundry` | RadioFoundry firmware | USB serial `1fc9:0094` (USB product contains RadioFoundry) | `.rfcp` | Same open-firmware image as OpenUV380; channels, contacts, zones, scan, RX groups, radio ID |
| `dm32uv` | Baofeng DM-32UV | Prolific serial `067b:23a3` | `.d32cp` | Channels, contacts, zones, scan, RX groups |
| `gd73` | Radioddity GD-73 | C7000 USB bulk `1206:0227` | `.g73cp` | Channels, contacts, zones, scan, RX groups |
| `dr1801uv` | Baofeng / BTECH DR-1801UV | Auctus A6 serial on `067b:23a3` | `.d18cp` | Channels, contacts, zones, scan, RX groups |
| `openrtx` | OpenRTX firmware (rtxlink) | USB CDC serial `0483:5740` @ 115200 | `.rtxc` / `.orxcp` | Channels (DMR/M17 + descr/geo + scan/RX indices), contacts, zones, header settings; CAT identify; multi-mem dump/flash; FS `.rtxc` |

udev rules: [`udev/69-codeplug-studio.rules`](../udev/69-codeplug-studio.rules).

## Notes by family

### Anytone / BTECH

- Dedicated dump memmaps for D878UV, D868UVE, D6X2UV, D6X2UV2 (qdMR offsets;
  non-overlapping regions). D168UV Identify reuses the D878UV map.
- D578UV Plus / II (`D578UV2`, FW V2.xx) is a first-class catalog alias of the
  D578UV / III CPS map (FW V1.xx) — same JSON + memmap, distinct Identify model.
- Dedicated optional-settings JSON: `d868uve.json`, `d6x2uv.json`,
  `d6x2uv2.json` (General Settings / APRS / extension / AES·ARC4 from qdmr;
  D168UV still uses `d878uv_v4.00.json`).
- Selective I/O (`read_parts` / `write_parts`, `CPS_IO_*`) can skip digital
  contacts (`CPS_IO_BASIC` / CLI `--no-contacts`). TYT DFU and OpenGD77 also
  implement `write_parts` by reading the radio contact region first so a
  full-image write leaves the on-radio contact DB unchanged.
- Callsign / user DB upload (`CPS_CAP_CALLSIGN_DB`): encode radioid.net
  `users.json` and write outside the codeplug image. D868/D878UV use the 200k
  layout; D878UV2 / D578 / D168 / D6X2UV2 use the 500k layout. Also on TYT
  UV380-family, OpenGD77/RadioFoundry, and DM-32UV. CLI:
  `callsign-db [-i users.json] [--fetch] [--fetch-only] [--country …] [--limit N] [--near ID]`.
  Without `-i`, uses XDG cache (`…/codeplug-studio/users.json`), downloading from
  radioid.net when missing or older than 7 days. Preflight prints loaded →
  country filter → write count / radio capacity; oversized selections are
  clipped to the device max.

### TYT / Retevis / Baofeng DM-1701

- Radio must be in program/DFU mode before Read/Write.
- MD-380/390 use a single-segment map (1000 channels/contacts); UV380 family
  (MD-UV380/390, MD-2017 / RT82, DM-1701 / RT84) is multi-bank. Official `.rdt`
  import/export is supported.
- Settings include general block @`0x002040`, menu hang/visibility @`0x0020f0`,
  side-button actions @`0x002100`, and one-touch slots @`0x002114` (qdmr layouts).
- Callsign DB (`CPS_CAP_CALLSIGN_DB`): UV380-family only (not MD-380/390).
  Index + entries @`0x200000` (max ~122k × `0x78`), DFU erase/write. Same
  CLI/GTK path as AnyTone (`callsign-db` / Callsigns).
- Selective restore (`write_parts` / `--no-contacts`): reads the contact region
  from the radio into the outbound image before the full DFU write.

### Radioddity GD-77 / RD-5R

- Contacts/zones/scan/RX groups decode from the same dump segments as channels
  (qdmr layouts; GD-77 ↔ RD-5R swap contacts vs scan-list addresses).
- Prefer edit-existing dumps — RD-5R cannot be built from a blank image reliably.
- Callsign DB (GD-77): HID banks 3/4, `ID-V001` header, up to 10920 × 12-byte
  entries (call only). Same `callsign-db` CLI / GTK Callsigns path.

### Talkgroups / contacts tools

- `import-tg [-i FILE.json|.csv] -o DUMP [--fetch] [--limit N]`: BrandMeister
  talkgroup object JSON or `id,name` CSV → new group contacts (skips existing IDs).
- GTK Contacts → “Import talkgroups” (cache / download / file).
- `copy-contacts -i SRC -o DST`: append missing contacts between same-family dumps.
- `copy-channels` / `copy-zones` / `copy-scan-lists` / `copy-rx-groups`: overwrite
  destination lists from a source dump (same family / backend).
- `restore --verify` / GTK Write → “Write + verify”: re-read and compare dump images.
- `import-repeaters -o DUMP (--city/--state | --grid | --lat/--lon) [--radius-mi N]
  [--radius-km N] [--bands …] [--mode fm|dmr|all]`: Hearham.com repeater list
  (XDG-cached) filtered by distance/band/mode → new channel slots (skips
  duplicate RX/TX). City/state is geocoded via OpenStreetMap Nominatim; radius
  defaults to 30 mi. GTK Channels → “Import repeaters…”. Attribution: repeater
  data from Hearham.com.

### OpenGD77 / OpenUV380 / OpenMD9600 / OpenDM1701

- Contacts/zones/scan/RX groups use qdmr OpenGD77Base layouts; FLASH addresses
  remap for UV380 (`0xa7620` / `0xad620` vs GD77 `0x87620` / `0x8d620`).
- Identify radio-type covers GD-77/S, DM-1801, RD-5R, MD-9600, MD-UV380,
  MD-380, DM-1701, MD-2017 (and RGB DM-1701); layout is GD77 vs UV380 family.
- Zones hold up to 80 channels (68 zones). Scan-list bank is present in the
  dump even though some OpenGD77 firmwares prefer zone scan.
- Probe skips USB devices whose product/manufacturer string contains
  `RadioFoundry` (those go to the `radiofoundry` backend).
- Callsign DB: compressed 6-bit FLASH user DB (GD77 @`0x30000` / UV380
  @`0x50000`); dual segment when needed. CLI/GTK `callsign-db` / Callsigns.
- Selective restore (`write_parts` / `--no-contacts`): reads FLASH contacts
  from the radio into the image before writing all segments.

### RadioFoundry

- Speaks the open-firmware CPS protocol RadioFoundry documents for qdmr
  interop (same R/X/C framing and UV380-family image as OpenUV380).
- Probe matches `1fc9:0094` only when the USB product or manufacturer
  contains `RadioFoundry`. Dump extension `.rfcp` (same on-disk layout as
  `.ogdcp`; either extension imports).
- **cps-fast** (debug-link `CODEPLUG` / `0x1C`): when the radio build has
  `CONFIG_CPS_FAST`, Read/Write use 4 KB LZ4 blocks with CRC-32 delta
  transfer and staged commit. If INFO is unavailable, falls back to the
  open-firmware CPS path.
- Openfw Write ends with save-and-reboot (`C` 6 0). cps-fast reloads the
  codeplug without reboot. Radio must be in normal RadioFoundry mode (not
  DFU / update mode).
- Callsign DB: same OpenUV380 FLASH layout as OpenGD77 UV380 family.

### GD-73

- Dense count-prefixed banks (qdmr `GD73Codeplug`); Unicode names; contact IDs
  are little-endian u32 (not BCD).

### DR-1801UV

- Contiguous `.d18cp` image; qdmr `DR1801UVCodeplug` banks. Contacts are a
  successor-linked list; RX groups have no stored name (UI shows “Group List N”).

### DM-32UV

- Multi-block virtual banks (qdmr `DM32UVCodeplug`): contact index @`0xb000`
  (inverted bitmap + sorted ID index), contacts @`0x44000` (170/block),
  zones @`0x5c000` (28/block, 1-based channel indices), scan @`0x11000`,
  RX groups @`0xf000` (member DMR IDs mapped to contact slots in the UI).
  Shares cable VID/PID `067b:23a3` with DR-1801UV; Identify (`PSEARCH` vs
  `BF1801`).
- Callsign DB: up to 50k entries @`0x278000` (header + `0x5c` records, 44/block);
  written as physical addresses (not virt-mapped codeplug blocks).

### OpenRTX

- rtxlink over SLIP: CAT identify (`IN`), FTM, FMP meminfo/dump/flash plus
  filesystem list/read/write, DAT block transfer (not classic XMODEM).
- Read dumps **all** memories into an `.orxcp` archive; Write restores matching
  sizes. Structured editors use OBCF `.rtxc` (also pulled from FS paths like
  `/codeplug.rtxc` when present, or extracted if an NVM blob starts with RTXC).
- Channel/contact/bank layouts follow `openrtx/include/core/cps.h`. Zone put
  rebuilds the packed bank section (grow/shrink membership; append one new bank).
  Channel/contact put grows header counts when writing past the end.
- After FTM the radio must be power-cycled to resume normal operation.

## Not covered yet

- OpenRTX scan-list / RX-group membership banks (OBCF stores per-channel
  indices only; GTK edits those indices)
- GPS roaming zone map canvas (DMS coordinate + zone-link editor is in GTK;
  no tile/WebKit map)

See [STATUS.md](STATUS.md) for the ordered backlog.
