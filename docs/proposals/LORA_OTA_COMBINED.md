---
title: "Firmware updates over LoRa — a combined approach"
subtitle: "Proposal of 7 November 2026, status updated 30 December 2026 (OTA2.13 published)"
lang: en
geometry: margin=2cm
---

[Version française](LORA_OTA_COMBINED_fr.md)

## Summary

Page transfer through a relay and operator-led updates between direct
neighbours are available. An 8 MB station can also store and serve an image
for another board model. Progress reports on the normal profile and the
operator-signed manifest are in the 15 December pre-releases. The
[24 December pre-release](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.4-20261224)
also changes the WebUI settings and the operator signing keys over LoRa. The
[25 December pre-release](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.6-20261225),
OTA2.6, also installs a signed patch created and sent by Graywolf. Tests,
reported in French: a
[Heltec V3.2 directly](../tests/2026-12-25/DELTA_APPLICATION_fr.md) and a
[TTGO with table P2 through a relay](../tests/2026-12-25/DELTA_RELAIS_fr.md).
Campaigns run by Graywolf and the shared transfer of one image have been
published since OTA2.8. The current version is [OTA2.13](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.13-20261230).

**Main limit.** In the published versions, a station can serve an image only if
the controller and the target also hear each other directly. A target out of the
controller's range needs the relayed transfer, where the controller sends the
whole image. Serving through one or more relays, campaigns that go on station by station,
compressed pages sent by Graywolf and the refusal of older versions are written
on development branches (OTA2.14) and tested on a computer only, not yet over
radio.

P2 stays experimental. The current radio update mechanism cannot change the
partition table, so sites will keep their installed layout until the next
local reflash.

## Implemented by 30 December 2026

- **Served updates.** Graywolf's **Served by** option lets the operator select
  a station to serve its running image, or an image from its depot, to a direct
  neighbour. The operator chooses each hop. The controller and the target must
  also hear each other.
- **Image depot.** Supported 8 MB boards use the upper 4 MiB of flash with
  the current partition table. They can store and serve an image for a
  different board model without installing it. A bench trial on 13 December
  verified an image served from a Heltec V3.2 depot to a TTGO LoRa32 V2.1,
  including the target's SHA-256 check, radio activation and boot
  confirmation. The trial covered this direct link.
- **Authorisation.** The serving station supplies the bytes. Graywolf
  authorises the target and the image by SHA-256 and signs activation.
  The operator-signed package manifest (Ed25519) is in the
  [15 December firmware pre-release](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.3-20261215):
  a station that requires it refuses any image the operator did not sign,
  whichever station supplies the bytes, and checks the key again at resume,
  activation and reactivation. Validated on the bench on 14 December 2026,
  including a served update from a depot.
- **Settings and keys over LoRa.** Firmware OTA2.4 and later accept
  signed `CFG=` commands for 80 WebUI settings, and `KEY=` commands that
  install, replace or remove an operator signing key and set the signature
  policy, so that a remote site needs no visit. These commands are accepted
  over LoRa only. A radio link change is held until the restart and comes
  back by itself after 10 minutes without confirmation. Graywolf's
  **Remote settings** panel sends them. Validated on the bench on 23 and
  24 December 2026, including the automatic return after a frequency change
  that cut the link.
- **P2 partition tables (experimental).** Opt-in builds reserve space for a
  patch and list the image depot in the table. The TTGO booted from both
  application slots and the Heltec V3.2 relayed for it; the QRP Labs table was
  only compiled. See the
  [bench results](../tests/2026-12-24/PARTITIONS_P2_fr.md) (in French).
- **Delta updates.** Graywolf creates and signs a patch, and the station
  rebuilds the complete image in its inactive slot. It checks the signature
  and its running image first, and activates the result only if its SHA-256 is
  the signed one. OTA2.6 was installed this way from Graywolf's window on a
  Heltec V3.2 directly and on a TTGO with table P2 through a relay. See the
  [results](../tests/2026-12-25/DELTA_FENETRE_OTA26_fr.md) (in French). 8 MB
  boards need no P2 table; a TTGO does.
- **Campaigns and shared transfer.** Graywolf updates several stations one after
  the other: consent of each station, optional time window, stop at the first
  error, pause, and unchanged confirmation and rollback. It can also send a
  complete image once to a group of two to four stations it hears directly,
  repairing losses with parity frames (firmware OTA2.8). Tried over radio with
  two stations, reported in French:
  [shared transfer](../tests/2026-12-26/DIFFUSION_GROUPE_fr.md).
- **Delta base check.** Graywolf compares the signed base SHA-256 with the
  running image reported by the authenticated `HELLO`. On the bench, through
  a relay, a different base was refused and the matching base was verified.
  See the [bench results](../tests/2026-12-24/BASE_DIFFERENTIEL_fr.md)
  (in French).
- **Additional command features.** Signed restart is available. The
  [Graywolf pre-release](https://github.com/moricef/graywolf/releases/tag/rxt-af58bd56)
  persists command counters per key and can resynchronise with stations
  running the [13 December firmware](https://github.com/moricef/LoRa_APRS_iGate/releases/tag/fw-ota2.3-20261213). On 26 December, a patch was also
  installed on that TTGO through two relays, after fixes in Graywolf made since
  pre-release `rxt-74212ff9`. See the
  [results](../tests/2026-12-26/DELTA_CHAINE_fr.md) (in French).

Served transfers require two direct RF links to the target: one from the serving
station, and one from the controller, which itself sends the signed commands, the
activation and the confirmation. In the published versions, Graywolf
refuses **Served by** when a relay is set, and a station busy relaying refuses to
serve. The original
controller-to-target transfer supports a relay, but does not use that relay's
image depot. The 4 MB TTGO has no image depot with the current layout.
Its microSD slot remains an option to investigate.

## Earlier bench results for relayed transfers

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

In the published versions, Graywolf does not send compressed pages: it sends the
complete image uncompressed, or a patch. The development branch sends them; the
four OTA2.13 images then shrink to about 74% of their size. A depot can also keep
them compressed and serve them as such; this last part has only been tested on a
computer.

This bench series left compressed-image activation, ESP32-S3 / SX1262 relayed
transfers, multiple relays, range and operation on a busy APRS channel untested.

## Layers of the combined approach

| Layer | Proposal | Status |
|---|---|---|
| Transport to one station | The page transfer above | Tested on the bench and on a network in service |
| Payload | Delta (detools/bsdiff, then xz with an 8 KB dictionary) for the application; codec and model sent whole; compressed pages as the fallback for a complete image | Delta installed over radio on a Heltec V3.2 and a TTGO with table P2; separate codec and model not implemented; compressed pages decoded by the firmware, sent by Graywolf on the development branch only |
| Firmware layout | Application, model and codec in separate partitions, each with an A and a B copy | To be agreed |
| Authorisation | Packages signed by the operator; profile switches requested only by authorised distributors | Signed manifest (Ed25519, two station key slots) validated on the bench; keys replaceable over radio with `KEY=` since OTA2.4; refusal of older versions on the development branch only |
| Several stations at once | Broadcast with parity repair, beside the acknowledged transfer | Tested on the bench with two stations |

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

P2 reserves the following space for a patch:

| Board | Reserved space |
|---|---|
| TTGO LoRa32 V2.1 (4 MB) | One area of 224 KiB |
| Heltec V3.2, QRP Labs (8 MB) | Two separate areas of 128 KiB |

No code joins the two areas, so a patch has to fit in one of them. The 203 KB
and 302 KB patches above exceed 128 KiB, and the 302 KB patch also exceeds the
TTGO area. On 8 MB boards the current code therefore does not use these areas:
the patch goes into an image depot slot. When a patch does not fit, the
complete image has to be sent.

## Two ways to run a campaign

**Piloted.** Available if the controller also hears each target directly. The operator updates a first
digipeater, then tells it to serve a station it hears well. In the 14 December
development builds, the serving station briefly returns to the normal profile
at a page boundary about once a minute. It reports committed bytes and
retransmitted blocks, then resumes the transfer. It also reports completion
or failure. During this time the controller can process ordinary APRS traffic.
Older combinations keep monitoring the transfer channel.

On 14 December, a Heltec V3.2 served a 1,806,144-byte TTGO image from
its depot. Graywolf accepted 17 signed reports including the final one.
After 150 seconds without a valid report, the controller briefly listened
for a signed page acknowledgement from the target. It resumed normal
service within 1.2 seconds on all three occasions. APRS reception continued
during monitoring. Graywolf verified the installed image after reboot.

Image transfer through verification took 26 min 27 s compared with 22 min
52 s on 13 December using the same profiles. The later run included 121
retransmitted blocks. These runs cannot isolate the cost of reporting.

**From Graywolf.** Available since version `rxt-638f9df8` (see above). The consent
of each station is a checkbox in its OTA settings in Graywolf, not a setting of
the station itself. Each station uses the transfer profile of its own settings.

**On an iGate alone (idea, outside the current work).** An iGate fed by MQTT or Wi-Fi receives a signed package and a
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

The proposed package signature and permission to request a profile switch
are separate. The serving station already needs no target command key to
serve the image that the controller has authorised.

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
decides. B can serve the image it runs or, on an 8 MB board, an image from its depot.
In the published versions, this spreading stops at the stations the controller hears directly. Sending a special image to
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
is still signed by the controller. In a relayed transfer, those signed commands go through the relay. For an image
served by a station this exists only on the development branch: in the published
versions, the target must be within the controller's direct range. Checking the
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

### Identifying the delta base

The existing `HELLO` and `GET_STATUS` replies
report the SHA-256 of the running application file after local or radio
installation. An all-zero digest means the image is unknown. A host
simulation checked both slots for all three builds with Graywolf's decoder.

On 13 December, after a USB install on a Heltec V3.2, Graywolf received an
authenticated `HELLO` reply over LoRa. Its SHA-256 matched both the application
file and the image read back over USB. The check sent no firmware.

## Field feedback, 29 and 30 December 2026

Jon N7UV updated three QRP Labs stations of his network to OTA2.11 by radio:
SOMTNP and WHTANK directly, then MINGMT through SOMTNP, with a Heltec V3.2
controller. He also stored an image in the SOMTNP depot in 17.9 minutes.

He then wanted SOMTNP to serve that image to MINGMT. MINGMT does not hear his
controller, and the published version does not handle this case. The update therefore used the
relayed transfer: the controller sent the whole image again, without using the
depot.

## Remaining work, in the proposed order

1. Try over radio, in one bench trial, what OTA2.14 adds and what has only been
   tested on a computer: serving a target out of the controller's range through
   one relay, then through two; a campaign that goes on station by station;
   compressed pages, activation included; the refusal of an older version.
2. Test the patch on a QRP Labs board and in the field.
   Decide on P2 for the TTGO: storing a patch there requires it, and its
   application slot is smaller. On 8 MB boards the patch goes into the image
   depot, without P2.
3. Measure report delivery and APRS availability on other profiles and
   under field conditions.
4. Try the shared transfer with three or four stations and in the field.
5. Choose the SF of a campaign from the SNR of RXT tuples.

## Open points

- Final partition sizes, model limit and the codec module interface.
- Cost of the initial 60-second report interval on different radio profiles.
- SNR thresholds for choosing SF7, SF9 or SF10.
- Next field trials: accessible sites first, never a site that will be out of reach.
