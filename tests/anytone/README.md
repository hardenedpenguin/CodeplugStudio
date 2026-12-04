# AnyTone Lossless Round-Trip Regression

## Purpose

Verify that an unmodified AnyTone ATCP image survives
binary, structured, and JSON conversion without unintended
changes to its contents.

The regression was developed against CodeplugStudio 0.0.2,
upstream revision b229a85.

## Defects addressed

The original structured encoder reconstructs records and
initializes entire memory regions even when the corresponding
configuration has not changed.

The corrections address four observed problems:

1. Unchanged channel records are unnecessarily reconstructed,
   discarding fields not represented in the structured model.
2. Channel and digital contact bitmap initialization overwrites
   padding outside the valid record-index range.
3. Initialization of VFO A/B zone selection tables overwrites
   entries belonging to inactive zones.
4. Scan-list encoding erases configuration fields not represented
   in the structured model.

## Running the regression

Requirements:

- Standard Linux build environment
- C11 compiler
- GNU Make
- Perl
- pkg-config
- libusb development libraries

From the repository root:

    ./tests/anytone/run-roundtrip.sh

The runner builds the application, generates a synthetic ATCP
fixture, compiles the regression harness, and executes three
independent conversion paths.

Test A:

    ATCP -> ATCP

Test B:

    ATCP -> C structures -> ATCP

Test C:

    ATCP -> C structures -> JSON -> C structures -> ATCP

All three resulting images must be byte-identical to the
original synthetic fixture.

A failed comparison produces a nonzero exit status.

## Synthetic fixture

The fixture generator constructs a deterministic, sparse
19,468-byte ATCP image containing seven memory segments.

No captured radio data, personal configuration, callsigns,
or subscriber databases are included.

The fixture is generated at runtime and removed with the
temporary regression output when the runner exits.

## Verified regression results

Synthetic fixture:

| Test | Original | Corrected |
| --- | ---: | ---: |
| Binary changed bytes | 0 | 0 |
| Structured changed bytes | 1006 | 0 |
| JSON changed bytes | 1006 | 0 |
| Changed memory segments | 5 | 0 |

Original implementation differences:

| Address | Changed bytes |
| --- | ---: |
| 0x00800000 | 3 |
| 0x01080000 | 1 |
| 0x024C1500 | 1 |
| 0x02500100 | 1000 |
| 0x02640000 | 1 |

The corrections were additionally verified against a private
D878UV2 acquisition containing 102 memory segments and
4,118,912 total bytes.

The original implementation introduced 7,436 unintended byte
changes during an unedited structured round trip. The corrected
implementation produced byte-identical output through all three
conversion paths.

The private acquisition is not distributed.

## Scope and limitations

This regression establishes no-edit preservation for the
tested fixtures only.

It does not establish:

- Lossless intentional channel editing.
- Correct initialization of newly allocated records.
- Correct record deletion and reference maintenance.
- Compatibility with every AnyTone model or firmware revision.
- Safe programming of physical radios.

Further validation is required for those operations.

## Hardware safety

All tests operate exclusively on local files.

The synthetic fixture is deliberately incomplete and is not
an operational radio codeplug.

NEVER upload the synthetic fixture to a physical radio.

No radio connection is required.
