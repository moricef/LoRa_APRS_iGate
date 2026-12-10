---
title: "A station serving its own image to a neighbour"
subtitle: "Design agreed 10 December 2026, branch feature/ota-serve"
lang: en
---

## Goal

A station B that runs a confirmed image sends that image to a neighbour C.
The controller A (Graywolf and its bridge board) authorises the update and
activates it, but does not send the image bytes and does not stay on the
transfer profile while B sends them. B never holds C's command key.

## What exists today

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

1. Graywolf, on the normal profile and through the existing route if C is out
   of A's range, opens C's session (HELLO) and sends the signed manifest
   (`WINDOW_START`).
2. Graywolf sends C a new signed command naming B as the serving source for
   this session. From then on C also accepts, from B only, untagged
   `WINDOW_DATA`, `WINDOW_QUERY`, `WINDOW_FINISH` and `RETURN_NORMAL` frames
   carrying the current session nonce. Every other operation still needs C's
   key. The authorisation ends with the session.
3. Graywolf sends B a signed command (B's key) with C's address, the session
   nonce, the manifest and the transfer profile. B accepts it only if the
   manifest matches its running image (size, SHA-256, board ID).
4. B and C use the transfer profile; A goes back to the normal profile. B runs
   the page, query and repair loop, reading pages from its running partition.
5. B ends with `WINDOW_FINISH` (C checks the SHA-256) and `RETURN_NORMAL`, and
   reports the result to the controller on the normal profile.
6. Graywolf checks C (HELLO) and sends the signed `WINDOW_ACTIVATE` and
   `CONFIRM`, as today.

Untagged frames can only write data that the final SHA-256 check then accepts
or rejects. A forged frame can make the transfer fail; it cannot get an image
activated.

## Open points

- Size of B's image when B was installed by USB, without a radio manifest:
  read it from the image header and hash the partition.
- How B and C enter and leave the transfer profile without A.
- What B reports, how often, and on which profile.
- Bench test needs three boards, or the bridge board as B serving its own
  image to one other board.

## Steps

1. Target: serving-source authorisation and untagged frames from that source.
2. Serving station: signed serve command and the page loop from flash.
3. Graywolf: serve mode in the engine and the OTA window.
4. Bench test, then a field test with Jon N7UV.
