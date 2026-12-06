# Backends

Each radio family lives under `backends/<id>/` and registers in
`common/src/cps_backends.c`. Do **not** link Qt/libqdmr — layouts are ported to
pure C (qdMR uses C++ `*_codeplug.cc`; Editcp `codeplugs.json` is a useful TYT
reference).

## Supported

| ID | Radios | Transport | Dump | Editors today |
|----|--------|-----------|------|---------------|
| `anytone` | Anytone D878UV / D878UV II / D578UV / D868UVE / D168UV, BTECH DMR-6X2UV / PRO | Serial program mode | `.atcp` | Channels, contacts, zones, radio IDs, scan, RX groups, schema settings |
| `nicfw` | TIDRADIO TD-H3 (nicFW) | Serial | `.h3cp` | Channels, settings, band plans |
| `tyt` | TYT MD-UV380/390, MD-380/390, MD-2017 / Retevis | STM32 DFU `0483:df11` | `.tytcp` / `.rdt` | Channels, contacts, zones, scan, RX groups, radio ID, settings |
| `radioddity` | Radioddity GD-77, Baofeng RD-5R(+) | USB HID `15a2:0073` | `.rdcp` | Channels, contacts, zones, scan, RX groups |
| `opengd77` | OpenGD77 / OpenUV380 | USB serial `1fc9:0094` (non-RadioFoundry) | `.ogdcp` | Channels, contacts, zones, scan, RX groups, radio ID |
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
- Dedicated optional-settings JSON: `d868uve.json`, `d6x2uv.json`,
  `d6x2uv2.json` (General Settings / APRS / extension / AES·ARC4 from qdmr;
  D168UV still uses `d878uv_v4.00.json`).
- Selective I/O (`read_parts` / `write_parts`, `CPS_IO_*`) can skip digital
  contacts (`CPS_IO_BASIC` / CLI `--no-contacts`).

### TYT / Retevis

- Radio must be in program/DFU mode before Read/Write.
- MD-380/390 use a single-segment map (1000 channels/contacts); UV380 family is
  multi-bank. Official `.rdt` import/export is supported.
- Settings include general block @`0x002040`, menu hang/visibility @`0x0020f0`,
  side-button actions @`0x002100`, and one-touch slots @`0x002114` (qdmr layouts).

### Radioddity GD-77 / RD-5R

- Contacts/zones/scan/RX groups decode from the same dump segments as channels
  (qdmr layouts; GD-77 ↔ RD-5R swap contacts vs scan-list addresses).
- Prefer edit-existing dumps — RD-5R cannot be built from a blank image reliably.

### OpenGD77 / OpenUV380

- Contacts/zones/scan/RX groups use qdmr OpenGD77Base layouts; FLASH addresses
  remap for UV380 (`0xa7620` / `0xad620` vs GD77 `0x87620` / `0x8d620`).
- Zones hold up to 80 channels (68 zones). Scan-list bank is present in the
  dump even though some OpenGD77 firmwares prefer zone scan.
- Probe skips USB devices whose product/manufacturer string contains
  `RadioFoundry` (those go to the `radiofoundry` backend).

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

- OpenRTX scan-list / RX-group **membership banks** — blocked: OBCF only
  stores per-channel indices (GTK spin editors). No list tables in the
  format until upstream extends OBCF; do not invent Studio-only banks.
- GPS roaming zone map canvas (DMS coordinate + zone-link editor is in GTK;
  no tile/WebKit map)
- Cotre CO06D (Auctus A6) — separate CPS family; needs hardware

See [STATUS.md](STATUS.md) for the ordered backlog.
