#!/usr/bin/perl

use strict;
use warnings;

my $path = shift or die "Output filename required\n";

my %segments;

# Synthetic channel bank.
my $bank = "\xff" x 16384;
my $channel = "\x00" x 64;

# Simplex frequency representation.
substr($channel, 0x00, 4) = pack('H8', '14550000');
substr($channel, 0x04, 4) = pack('H8', '14550000');

# Synthetic channel name.
substr($channel, 0x23, 16) =
    pack('a16', 'TEST CHANNEL');

# Unmodeled field preservation marker.
substr($channel, 0x35, 1) = "\x01";

substr($bank, 0, 64) = $channel;

# Corresponding channel extension.
my $extension = "\x00" x 64;
substr($extension, 3, 1) = "\x01";
substr($bank, 8192, 64) = $extension;

$segments{0x00800000} = $bank;

# Channel bitmap with deliberate padding marker.
my $channel_bitmap = "\x00" x 512;

vec($channel_bitmap, 0, 1) = 1;
substr($channel_bitmap, 500, 1) = "\xa5";

$segments{0x024c1500} = $channel_bitmap;

# Inverted contact bitmap with padding marker.
my $contact_bitmap = "\xff" x 1264;

substr($contact_bitmap, 1250, 1) = "\x5a";

$segments{0x02640000} = $contact_bitmap;

# No active zones.
$segments{0x024c1300} = "\x00" x 32;

# Inactive VFO A/B zone selection tables.
$segments{0x02500100} = "\x00" x 1012;

# One active scan list.
my $scan_bitmap = "\x00" x 32;
vec($scan_bitmap, 0, 1) = 1;

$segments{0x024c1340} = $scan_bitmap;

# Synthetic scan-list record.
my $scan = "\xff" x 144;

substr($scan, 0x00, 1) = "\x00";
substr($scan, 0x01, 1) = "\x12";

substr($scan, 0x0f, 16) =
    pack('a16', 'TEST SCAN');

substr($scan, 0x20, 2) = pack('v', 0);

$segments{0x01080000} = $scan;

# Serialize the synthetic ATCP container.
open my $fh, '>:raw', $path or die "$path: $!\n";

print {$fh} pack(
    'a4 V a8 a8 C x3 V',
    'ATCP',
    1,
    'D878UV2',
    'TEST',
    7,
    scalar keys %segments
) or die "Header write failed\n";

for my $addr (sort {$a <=> $b} keys %segments) {
    my $data = $segments{$addr};

    print {$fh} pack('V2', $addr, length($data)),
        $data or die "Segment write failed\n";

    printf "Segment 0x%08X: %u bytes\n",
        $addr, length($data);
}

close $fh or die "Close failed: $!\n";

printf "\nSynthetic segments generated: %u\n",
    scalar keys %segments;

print "No original radio data used.\n";
