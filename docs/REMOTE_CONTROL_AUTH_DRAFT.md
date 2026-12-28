# Authenticated remote control over LoRa APRS — design draft

Status: v1 implementation in progress, **disabled until a key is installed**. This is a
separate application protocol carried by LoRa APRS messages; it does not change
the LoRa APRS JSON reception protocol or RXT.

## Validated v1 scope — KISS principle

The first version is deliberately minimal: one random secret key per iGate,
one Graywolf controller, one persistent counter, a readable clear-text command
and an HMAC computed by standard cryptographic libraries. It protects
`?EM=ON/OFF`, `?TX=ON/OFF` and `?COMMIT`.
`RXT=ON`, `RXT=OFF`, and `RXT=?` also require authentication, including
when no authentication key is configured. Once enabled, unsigned forms of
these state-changing commands are rejected.

Version 1 has no multiple accounts, certificates, clock synchronization or
shared key between several controllers. Advanced key rotation and multiple
controllers remain outside this scope.

## Existing behavior and scope

`src/query_utils.cpp` accepts privileged `?EM=ON/OFF`, `?TX=ON/OFF` and
`?COMMIT` commands when the apparent source matches the configured manager
list. `src/station_utils.cpp` also permits a trailing `*` wildcard in that
list. The RF-only switch limits the transport, not source spoofing. Current
APRS acknowledgements are transport receipts, not proof that a command was
authenticated or applied.

The first protected scope should be exactly those state-changing commands.
Public read-only queries (`?APRSV`, `?APRSP`, `?APRSL`, `?APRSSR`) need not change.
No firmware implementation should be enabled until sender and receiver test
vectors, persistence behavior and recovery have been agreed.

## Security properties required

1. A receiver acts only on a command intended for its **exact** configured
   control identity. A copied command for another asset must fail.
2. The controller identity, target identity, protocol version, key identifier,
   counter and **exact command bytes** are authenticated together. The mutable
   TNC2 path, digipeater markers and APRS-IS q constructs are not signed.
3. A recorded packet cannot execute a command again, including after a reboot
   or when identical copies arrive through multiple RF paths.
4. An incorrect tag, unknown key, already-consumed or stale counter, malformed
   message or unsupported action cannot change configuration. Authentication
   occurs before dispatch to existing query handlers.
5. The receiver's persistent anti-replay state is updated *before* the action.
   A power loss may consume a counter without performing the action; it must
   never enable the same counter to execute the action twice. The controller
   can query state and submit a fresh counter.
6. A transport APRS ACK and an authenticated application result are distinct.
   The sender must not label a command successful merely because an APRS ACK
   arrived or because Graywolf queued a TNC2 packet.

## Proposed mechanism

Use a secret specific to the iGate and its single Graywolf controller, plus a
counter that the sender allocates monotonically. RF delivery may reorder
different commands, so the receiver maintains a bounded replay window rather
than requiring strictly ordered arrival.
Compute a message authentication code over a byte-exact, versioned envelope
containing the fields in rule 2. HMAC-SHA-256 is the initial candidate; the
tag length and its printable on-air encoding must be fixed after an airtime and
security review. This is **not** a bare six-digit HOTP code appended to a
command: such a code is not bound to the requested action. The counter has the
useful no-clock property of HOTP, but the complete command is authenticated.

### v1 wire format

The APRS message body is:

```text
!RC1:A:<uppercase-base36-counter>:<command>:<base64url-tag>
```

`A` is the v1 key identifier. The counter is a non-zero 64-bit integer in
uppercase base 36 without leading zeroes. The accepted management commands are
`EM=ON`, `EM=OFF`, `TX=ON`, `TX=OFF`, `COMMIT`, `RXT=ON`, `RXT=OFF`, and `RXT=?`. The tag is the first 12
bytes of HMAC-SHA-256 encoded as unpadded Base64URL, exactly 16 characters.

The authenticated bytes are concatenated in this order:

```text
"LORA-APRS-RC"
0x01
uint16_be(controller length) || exact controller bytes
uint16_be(target length)     || exact target bytes
"A"
uint64_be(counter)
uint16_be(command length)    || exact command bytes
```

Strings are their transmitted ASCII bytes without a terminator. The APRS path,
`*` marks, q constructs and APRS message number `{nnn` are excluded because
they may change in transit.

v1 test vector: Base64URL key
`AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8`, controller `F4MLV-2`, target
`F4MLV-10`, counter 71 (`1Z`), command `TX=OFF`, tag
`OLkaJxyKIXBM9SrF`. The complete body is:

```text
!RC1:A:1Z:TX=OFF:OLkaJxyKIXBM9SrF
```

Keep one secret, one high-water counter and a 64-bit replay bitmap on each
asset. Bit zero records the high-water value and the remaining bits record the
preceding 63 values. A correctly authenticated, previously unseen counter in
that window is accepted once even if a later counter arrived first. A value
outside the window or whose bit is already set is rejected as replay.
Counters are unsigned and must never wrap or reset with a reboot. The sender
must reserve/persist a counter before emitting a command, so a crash cannot
reuse it. The receiver must durably update the complete replay state before
dispatch. Do not share the key with another operator application.

The device may answer a duplicate with an explicit "already accepted" result,
but it must never re-execute it. An application result should identify the
authenticated request, state whether it was applied, rejected or already
accepted, and be authenticated if the controller is to rely on it. Reply
authentication and persistence of the last result require a separate design
decision; neither is supplied by the ordinary APRS ACK.

### Counter resynchronisation (`RCC`) — 13 December 2026

A controller that lost its counter (database lost, new key entry) would send
counters the iGate already accepted, and the iGate silently ignores them. The
iGate therefore reports its highest accepted counter to its authorised
controller, in one authenticated answer:

```text
RCC <highest accepted counter, base 36> <nonce> <tag>
```

The tag is HMAC-SHA-256 under the command key over the ASCII domain
`LORA-APRS-RCC`, a version byte `1`, then the controller Callsign-SSID, the
iGate `Config.callsign` and the nonce, each as a 2-byte big-endian length and
its bytes, and the counter as 8 big-endian bytes; truncated to 12 bytes and
Base64URL-encoded without padding (16 characters), like command tags. The
` *xy*` marker that ends every iGate answer is not part of it.

The answer is sent in two cases:

- to the unsigned query `?RCC <nonce>` (nonce: 1 to 13 characters `0-9A-Z`),
  only when a key is installed, the sender is the authorised controller, and
  the query does not come from APRS-IS while commands are RF-only;
- unprompted, when a signed command (ordinary or `OTA=`) arrives with a
  counter at least 64 below the highest accepted one. Such a command is not
  run; the nonce is its counter, in base 36. A retry inside the replay window
  stays a silent duplicate.

The controller accepts an answer only if the tag verifies and the nonce is one
it sent, and it only ever raises its counter. A replayed genuine answer can
therefore only report a counter the iGate really reached, which changes
nothing; a forged high counter is rejected by the tag. After an unprompted
answer, the controller may sign the refused command again with a new counter:
it was not run. It must not resend a command merely because no reply arrived.

Implementation: `REMOTE_AUTH::counterAnswer` (`src/remote_auth.cpp`), called
from `src/query_utils.cpp` and, for `OTA=` commands, from `src/rf_ota.cpp`.
Graywolf `rxt-af58bd56` implements the controller side. Verified over RF on
13 December 2026 with a TTGO: `?RCC` answered with the iGate's counter, and a
command refused at counter 2 against an iGate at 101, answered, then run once
at counter 102.

## Deployment and compatibility

- Provision secrets through a trusted local/admin path, not in a plaintext RF
  command. Never expose them in JSON configuration backups, logs, WebUI GETs,
  APRS-IS, RXT or packet diagnostics. Define key replacement and loss recovery.
- Keep protected commands disabled by default until a key is installed.
  Decide explicitly whether legacy callsign-only state-changing commands are
  then rejected; silently accepting both would nullify the protection.
- Preserve receive-only JSON ingestion. A JSON event, even one whose packet
  is AX.25-representable, never authorizes remote-control execution.
- Graywolf can be the first controller, using its authenticated message
  composer and explicitly configured TNC2 TX channel. The wire format must
  remain application-independent so another client can generate commands.
- Existing APRS message addressee fields have a nine-character limit. Either
  constrain the first version's control target identity to that limit or
  define a separate TNC2-compatible control datagram; do not pretend all
  extended identities fit the historic APRS message field.
- Check the applicable amateur-radio rules for authenticated control traffic
  before field deployment. This draft does not assert that every jurisdiction
  permits every proposed on-air encoding.

## Tests required before RF enablement

Independent sender/receiver vectors; modified action/target/source/counter;
wrong key and key ID; duplicate reception by two iGates; out-of-order delivery;
sender and receiver reboot at every persistence boundary; malformed and
oversize fields; no action on APRS ACK alone; explicit result states; exact
extended identity comparison; maximum-size/airtime checks on each supported
radio profile. A hardware test must confirm the same command is never applied
twice after retransmission or power loss.

## Decisions left beyond v1

1. How authenticated results are returned, deduplicated and displayed.
2. Advanced key rotation, plus physical recovery for inaccessible
   remote assets.
3. Migration policy for existing manager-whitelist commands and the RF-only
   switch.

References: [RFC 4226 (HOTP)](https://www.rfc-editor.org/rfc/rfc4226) and
[RFC 2104 (HMAC)](https://www.rfc-editor.org/rfc/rfc2104).

## Remote RXT control

In Graywolf, sign `RXT=ON`, `RXT=OFF`, or `RXT=?`, without prepending `?`
to the command to sign. The reply is `RXT=ON` or `RXT=OFF`. These commands
change `rxtEnabled` immediately, matching the WebUI: this enables or disables
appending local measurements to eligible relayed RF packets. Decoding and
forwarding measurements already present remain active.

The change is in RAM. Send a signed `COMMIT` to save the configuration;
otherwise a restart reloads the saved value. Unsigned RXT commands are
rejected, even for a manager and even without a configured key. The existing
RF-only restriction also applies to RXT commands.

The experimental OTA variant also accepts the profile commands
[documented here](proposals/LORA_OTA_BENCH_fr.md#commandes-aprs-authentifiées--premier-essai-radio).

## Burst transmission test (`TEST=`) — 26 December 2026

To find out whether a station disturbs other equipment on its site. Signed
commands, accepted over LoRa only:

| Command | Effect |
|---|---|
| `TEST=BURST` | 5 s bursts, 10 s silences, 30 s in total |
| `TEST=BURST,<on>,<off>,<total>` | Same bursts with these durations in seconds; bursts of 10 s and total of 300 s at most |
| `TEST=BURST,<on>,<off>,<total>,<kHz>,<bandwidth>,<SF>` | Same test on another frequency (in kHz), bandwidth (`62`, `125`, `250` or `500`) and SF |
| `TEST=STOP` | Stops at once |
| `TEST=?` | State, time left and number of frames sent |

- **Transmission:** usual power; usual frequency, SF and bandwidth, or those
  of the command, within 10 MHz of the usual transmit frequency and the limits of the
  chip. The frames, 48 bytes long or 255 on fast settings, hold the callsign, the tactical name and a number; no station decodes
  their type `3C FF 7C`, so they are neither relayed nor sent to APRS-IS. A
  burst does not wait for a free channel.
- **Silences:** the station listens on its usual setting and accepts `TEST=STOP`, `TEST=?`, `TX=`
  and `RESTART`. Any other signed command gets the state of the test and is
  not executed. A whole silence follows each answer. A silence shorter than
  twice the duration of a command, plus one second, does not let `TEST=STOP`
  in: the answer then carries `NO REMOTE STOP`, and the test only ends on
  time or on site.
- **End:** the station stops by itself after the total time. Nothing is
  stored, so a restart does not resume the test.
- **Service:** relaying, beacons and gateway traffic are suspended, then
  resumed.
- **Refused:** during an OTA update, in eco mode, with TX off. LoRa OTA is
  refused during the test.

## Local diagnostics and digi role - 8 December 2026 correction

On the OTA branch, local RF messages are processed even with digipeating
and APRS-IS disabled. Authentication, management restrictions and duplicate
execution protection are unchanged. This processing does not authorize
relaying when the digi is disabled; TX off still prevents transmissions
until an authorized TX on is executed.

`?APRSV` now returns the UTC build date and time, identical to **Build date**
in the WebUI, instead of the old fixed version date. This requires new
firmware and cannot retrospectively identify older OTA2.3 builds. Host tests
and compilation do not replace a radio test of this new build.
