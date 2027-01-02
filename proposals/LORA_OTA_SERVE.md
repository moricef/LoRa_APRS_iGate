---
title: "Serving an application image to a neighbour"
subtitle: "Design agreed 10 December 2026, implementation updated 14 December 2026"
lang: en
---

## Goal

Station B sends its running image or a complete image from its depot to neighbour C.
The controller A (Graywolf and its bridge board) authorises the update and
activates it, but does not send the image bytes and does not stay on the
transfer profile while B sends them. B never holds C's command key.

## Original controller-driven transfer

Graywolf drives the whole transfer (`nativeEngine.update`,
`pkg/radioota/native.go`): HELLO, `WINDOW_START` carrying the manifest (size,
SHA-256, board ID), pages of 4 KB sent as 128-byte `WINDOW_DATA` blocks,
`WINDOW_QUERY` for the page bitmap, repairs, then `WINDOW_ACTIVATE` and
`CONFIRM` on the normal profile.

Every frame accepted by the target carries an HMAC tag computed with the
target's command key (`equalTag`, `src/rf_ota.cpp`; `otaTag`,
`src/remote_auth.cpp`). The target compares the SHA-256 of the received image
with the manifest before an image can be activated (`FlashStore::finish`).
Replies are addressed to the sender of the request (`reply`, bytes 19 to 26).

A station updated by radio knows the size and SHA-256 of its running image
(`runningManifest`) and can hash its running partition (`hashPartition`).

## Design

1. Graywolf opens authenticated sessions with C and B on the normal profile.
   All three radios switch to the transfer profile before Graywolf sends
   the signed manifest (`WINDOW_START`) to C. B always needs a direct link to
   C. When A does not hear C, B must also be the only relay to C: see
   "Target out of the controller's range".
2. Graywolf sends C a new signed command naming B as the serving source for
   this session. From then on C also accepts, from B only, untagged
   `WINDOW_DATA`, `WINDOW_QUERY`, `WINDOW_FINISH` and `RETURN_NORMAL` frames
   carrying the current session nonce. Every other operation still needs C's
   key. The authorisation ends with the session.
3. Graywolf sends B a signed command (B's key) with C's address, the session
   nonce, the manifest and the transfer profile. B accepts it only if the
   manifest matches its running image or a complete image in its depot
   (size, SHA-256, board ID).
4. B sends pages, queries C for missing blocks and repairs them. A can
   return to the normal profile when both A and B support reports.
5. B ends with `WINDOW_FINISH` (C checks the SHA-256) and `RETURN_NORMAL`, and
   reports the result to the controller on the normal profile.
6. Graywolf requires a signed `WINDOW_FINISH` reply from C on the normal
   profile before activation. It then verifies the boot and confirms C.

Untagged frames can only write data that the final SHA-256 check then accepts
or rejects. A forged frame can make the transfer fail; it cannot get an image
activated.

## Target out of the controller's range

Status 30 December 2026 (OTA2.14, not published): implemented on branch `feature/serve-relay` of both
repositories, [verified over radio on the bench](../tests/2026-12-30/SERVICE_PAR_RELAIS_OTA2.14_fr.md)
through one relay, then two. All bench stations were in range of each other.

B is the last relay of the route to C and the serving station. Graywolf probes B
with `GET_STATUS` at offset `0x53525602` before it changes anything on C; B
returns that value if its firmware can do both. A then sends its signed orders
to C through B. B changes profile with the route, so Graywolf does not send it
`PREPARE_FAST`. B accepts `SERVE` while relaying only for the target of its
route and the session nonce it has just relayed. C needs no new firmware if it
already supports served transfers: it accepts the direct frames of the station
named by `SERVE_SOURCE` although its other orders come through a relay.

A does not hear C's page acknowledgements. Progress comes from B's signed
reports, or from the offsets of B's untagged queries, which are only an
indication. The proof stays C's signed `WINDOW_FINISH` reply, requested through
the relay on the normal profile, before activation.

With other relays before B (A > R1 > B > C), the orders for B travel in the same
route envelopes as those for C. R1 passes on an order for a station other than
C only when a relay follows it, and only for the session, status, serving and
restart operations. B recognises its own callsign, checks the order in its own
session and answers through the route. B keeps the nonce of C's session apart
from its own.

During the transfer R1 receives nothing, so it returns to APRS service after
60 s. B sends its signed reports through R1 on the normal profile. A cannot
order B on the transfer profile: B therefore listens on the normal profile
after one report in four, for the number of seconds that A gives in the 65th
byte of `SERVE` (2 to 45). All relays, B and the USB controller need this
firmware; Graywolf checks before it changes anything on C.

Limits: same service profile for all stations; at most four relays, B included.

## Progress on the normal profile

Graywolf probes B with `GET_STATUS` at offset `0x53525601`. A capable B
returns that value in the written field. A's USB bridge answers
`BRIDGE WATCH?` when its own RX settings match the normal profile. With both
capabilities, Graywolf appends a byte of 1 to the 64-byte `SERVE` body.
Without either capability it keeps the original body and listens to C's
authenticated ACKs on the transfer profile. C needs no firmware change.

In `BRIDGE WATCH`, A resumes normal APRS processing. Its USB port stays
reserved for the job. At the first completed page after 60 seconds, B
briefly selects its service profile to send an authenticated `SERVE_STATUS`
and immediately restores the transfer profile. C keeps its profile and
session. The report uses B's session nonce and key, an increasing sequence
in the offset field, state, failure code, committed bytes, total bytes and
cumulative retransmitted blocks. Completion and failure are reported twice,
with a 1.5 second gap. A report alone cannot authorise activation.

Graywolf ignores malformed, stale and unauthenticated reports. After 150
seconds of silence it resumes listening to C on the transfer profile.
As soon as a signed page acknowledgement from C confirms further progress,
A returns to the normal profile if more pages remain. The sequence number
and retransmission count are retained across this check.
A pause or server restart request also returns A to the transfer profile so it can
send a signed order during B's existing listening windows.

## Compressed depot images

A depot slot can hold an image as compressed pages (`WINDOW_START` coding 1).
At `WINDOW_FINISH` the station decodes the whole container and checks the
SHA-256 of the image before listing the slot. `DEPOT_STATUS` with offset 1 adds
the size of each container after the two slot records.

`SERVE` names either size. With the container size, B sends the stored pages
unchanged and C decodes them. With the image size, B decodes each page before
sending it, for a target that only takes plain images. B always sends the
firmware it is running uncompressed.

Earlier firmware ignores a depot index that lists a compressed image, so it
cannot serve the container as if it were an image.

Status on 30 December 2026: tried by radio on the bench, one image stored, served
to a target through its serving station, installed and confirmed. Not yet tried
through two relays, nor for a target that only takes plain images.

## Validation

The [14 December bench test](../tests/2026-12-14/RAPPORTS_OTA_fr.md)
verified two complete transfers from a Heltec depot to a TTGO target.
After the controller recovery fix, three gaps in the signed reports
triggered brief checks on the transfer profile. Each check returned to
the service profile in less than 1.2 seconds. The controller received
APRS traffic while monitoring. Field performance remains unmeasured.
