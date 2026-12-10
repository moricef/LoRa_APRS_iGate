---
title: "Firmware updates over LoRa — a combined approach"
subtitle: "Proposal for discussion, 7 November 2026"
lang: en
geometry: margin=2cm
---

## Summary

Three directions are on the table: a tested page transfer through a relay, delta
updates with a split firmware layout, and campaigns run either automatically or
step by step by an operator. They do not compete. They are layers of one
system, built on the same target behaviour: check a signed package, accept a
signed profile switch, receive, verify, activate, confirm.

One decision cannot wait: the partition table. It cannot be changed over the
air, so the layout installed at the next site visits is the layout those sites
keep.

## What is tested today

Bench, TTGO LoRa32 V2.1 with SX1278, controller → one relay → target, same site.

| Function | Status |
|---|---|
| Transfer in 4 KB pages, bitmap acknowledgements, repair cache in the relay | Validated: complete image through one relay |
| Resume from flash after a target reset, a relay restart or a power cut | Validated on short transfers |
| Temporary fast profile (BW500/SF7) by signed command, automatic return when its lease expires | Validated |
| Activation as a separate signed command, radio confirmation after boot, rollback otherwise | Validated (uncompressed images) |
| Relay and target routes set by signed APRS commands (`OTA=RELAY,<target>`, `OTA=VIA,<relay>`) | Validated: both routes set by radio, routed transfer started with the new route key, 241 KB written then interrupted on purpose |
| Image installed locally (web page or USB) accepted at boot; radio-activated images still wait for the radio confirmation | Validated on the relay board |
| Compressed pages: each 4 KB page deflated on its own, decoded on the target before writing | 64 KB sample through the relay, decoded SHA-256 verified on the target; full image 27% smaller (1,298,854 instead of 1,778,688 bytes) |

Not tested: activation of a compressed image, ESP32-S3 / SX1262 builds (they
compile), more than one relay, range, a busy APRS channel.

## Layers of the combined approach

| Layer | Proposal | Status |
|---|---|---|
| Transport to one station | The page transfer above | Tested on the bench |
| Payload | Delta (detools/bsdiff, then xz with an 8 KB dictionary) for the application; codec and model sent whole; compressed pages as the fallback for a complete image | Delta sizes measured on real builds; not run on a board |
| Firmware layout | Application, model and codec in separate partitions, each with an A and a B copy | To be agreed |
| Authorisation | Packages signed by the operator; profile switches requested only by authorised distributors | To be designed |
| Several stations at once | Broadcast with forward error correction, beside the acknowledged transfer | Later |

### Measured patch sizes

| Change between two builds | Patch | Tool |
|---|---:|---|
| Web page label only | 46.5 KB (2.6% of the image) | xdelta3 |
| Page decompression added | 203 KB (11.3%) | xdelta3 |
| 17 lines added | 20.6 KB | detools + xz |
| Whole-text PPM to LACF 2.0 | 302 KB | detools + xz |

Most of a patch comes from code that moves: the same source built twice differs
by 495 bytes. Keeping the model and the codec outside the application is what
keeps format changes small.

## Two ways to run a campaign

Both use the same firmware. Only the sender of the commands changes.

**Piloted.** The operator updates a first digipeater, then tells it to serve a
station it hears well and the operator does not. During the transfer the
serving digipeater returns briefly to the normal profile to report progress,
repairs and errors. The operator decides each next step. When both stations
use the same board, the serving digipeater can send its own confirmed image
from its running partition, with no extra storage.

**Automatic.** An iGate fed by MQTT or Wi-Fi receives a signed package and a
campaign: stations, time windows, and SNR thresholds taken from RXT tuples and
the neighbour table (SF7, SF9 or SF10 depending on the link). It proceeds on
its own and reports.

Safeguards for automatic campaigns:

- each station opts in by a setting;
- a limit on the number of digipeaters off the APRS channel at the same time;
- stop at the first error;
- operator pause and abort at any time;
- the boot confirmation and rollback stay as they are.

### Two separate rights

Providing a package (signed by the operator) and requesting a profile switch
(authorised distributors) are separate. A digipeater or an iGate can then serve
an image without holding the target's secret, and without being able to
produce one.

## The partition table

Proposed application slots are 1,664 KB each. The current update-capable build
is 1,785,765 bytes, so it fits only once the model and the codec are moved out
of the application; the application alone is estimated, not measured, at about
1,450 KB. The sizes, the model limit and the module interface have to be agreed
before the first release that uses them, and before sites that will be out of
reach receive firmware.

## Field feedback, 9 December 2026

Jon N7UV ran a relayed transfer on his own network and raised the points below.
They confirm the piloted campaign above and add three elements.

**Availability.** The relay does not forward frame by frame: it caches a 4 KB
page from the controller, then forwards it to the target and repairs it. But
during a relayed transfer the controller, the relay and the target all stay on
the transfer profile for the whole operation, so the relay and the target both
stop serving their users for its full length. A transfer A → B, then later
B → C, takes about the same airtime, since every byte crosses both hops anyway,
but C stays in service during the first half. With one image sent A → B once
and then served by B to several neighbours, it also saves airtime.

**Two uses, two methods.** Spreading a new release: each confirmed station
becomes a source for its direct neighbours, step by step as the operator
decides. B can serve only the image it runs, so only to stations of the same
board variant, and only until it is updated again. Sending a special image to
one station out of the controller's range: the existing relayed transfer.

**Image depot.** A relay could also keep an image it does not run, for another
board model, and serve it without installing it. This needs room for about
1.8 MB. With the current 4 MB layout (two 1,920 KB application slots, 128 KB
SPIFFS, 64 KB coredump) the only space is the relay's own inactive slot, which
holds its own update and resume point. The TTGO variants have a microSD slot.
The flash size of the QRP Labs LightGateway Plus is not published by QRP Labs.
On 10 December 2026 Jon N7UV read one of his boards over USB: 8 MB of flash,
with our partition table (two 1,920 KB application slots from 0x10000, SPIFFS
at 0x3D0000, coredump at 0x3F0000) and the upper 4 MB (4,194,304 bytes)
unused. The Heltec V3.2 (ESP32-S3FN8) also has 8 MB. Only the TTGO has 4 MB.

**Rights.** Serving the bytes and authorising an update stay separate, as in
"Two separate rights": the controller authorises one target and one image
(SHA-256), the serving station only provides data, and activation on the target
is still signed by the controller. When the target is out of the controller's
range, those signed commands go through the relay, as today. Checking the
SHA-256 alone does not authorise anything.

**Delta sizes on the published OTA2.3 builds (TTGO, xdelta3 -9).** These are
larger than the "few tens of KB" hoped for:

| Change | Patch |
|---|---:|
| 26 November → 8 December builds | 87 KB |
| 8 December → 9 December (one return-path function changed) | 92 KB |
| 9 December, two-path observation added | 214 KB |

The full image is 1,796 KB, 1,203 KB with zstd -19. At the bench rate of
16 November (1,788,640 bytes in 69 minutes), and assuming the rate scales, a
90 KB patch would take 3 to 4 minutes and a 214 KB patch about 8 minutes. Why a
one-function change gives 92 KB is not measured; likely causes are the build
date inside the compressed web pages, which changes the compressed stream that
follows it, and code addresses that move. Espressif offers a delta update
component (`esp_delta_ota`); it has not been checked with our Arduino core.

## Proposed order

1. Agree the partition layout and the model limit.
2. Signed package manifest; `HELLO` reports the SHA-256 of the running
   application, so a delta can check its base.
3. Delta applied in order into the inactive slot, on the page transport, with
   resume by patch position.
4. Piloted store-and-forward, with status reports on the normal profile.
5. Broadcast with forward error correction, and automatic campaigns.

## Open points

- Partition sizes, model limit and the codec module interface.
- Signature scheme and key handling.
- Status report interval during a transfer, and its cost in transfer time.
- SNR thresholds for choosing SF7, SF9 or SF10.
- Field trials: accessible sites first, never a site that will be out of reach.
