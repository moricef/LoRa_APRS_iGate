# LACF 3.0.0-dev.2 — RF test of 15 December 2026

[Français](LACF_3_RF_fr.md)

**26 cases checked on three boards.** BALEST received the 26 frames sent
by F4MLV-2 and the 16 copies sent by GENATX. In the other ten cases,
GENATX sent no copy during the observation window.

## First series, one relay

| Station | Board | Role |
|---|---|---|
| F4MLV-2 | TTGO LoRa32 V2.1 | Transmitter |
| GENATX | Heltec WiFi LoRa 32 V3.2 | Receiver and relay, mode 2 |
| BALEST | TTGO LoRa32 V2.1 | Independent receiver, transmission disabled |

Common profile 434.100 MHz, SF7, BW 125 kHz, CR 4/5, power set to 2 dBm.
The bench uses an instrumented build of `4.0.2RXT-LACF3-dev.2` (`ae61208`,
option `LACF_RF_TEST`). A USB loop drives the test suites through the
firmware's radio and relay functions. GENATX relays only the test source.
Network services are disabled.

The USB captures separate the bytes received before decoding, the packets
delivered over TNC2 and the bytes handed to the radio for transmission.
For each case, BALEST received the same bytes as GENATX on the direct path
and, when a relay took place, the same bytes as those GENATX sent. The
check window lasts 1.6 s from the transmit command.

### Results of the first series

| Case | Source frames | Copies received | Observation |
|---|---:|---:|---|
| Two successive beacons | 2 | 2 | The four capability bytes are present on the first one and its copy only. |
| Positions, PPM content and escaped destination | 4 | 4 | Both positions, the direct destination `APLRT1` and the escaped destination `APXYZ9` are restored. |
| APRS message and ack | 2 | 2 | GENATX adds no RXT tuple. |
| Paths `WIDE2-2` and `WIDE1-2` | 2 | 1 | The first becomes `GENATX*,WIDE2-1`. The second is delivered as is, without a relay. |
| Incomplete earlier RXT tuple | 1 | 1 | The four bytes are kept in the binary frame. |
| Unknown model 1 or unknown destination code 100 | 2 | 2 | The relay keeps the protected content. No TNC2 delivery on GENATX or BALEST. |
| Invalid frames | 7 | 0 | Both stations refuse the seven frames, with no TNC2 delivery. |
| Types `3C FF 01` and `3C FF 02` | 2 | 2 | Each copy keeps its type and APRS content. Type 01 also carries the relay's RXT. |
| 255-byte limit | 4 | 2 | All four frames are decoded on the direct path. Two copies fit within the limit. |

The first ten cases use the firmware encoder. The four values of the type
03 `kind` field are covered, with and without a position, in plain text
and in PPM. The ten frames are identical to those produced by the Python
reference `hb3` of proposal `c6f91d6`. The other cases use USB byte
injection, except type 02, produced by the native draft 0 encoder. The
check of type 03 copies takes the tuple measured by the relay and verifies
the path, the protected bytes, the CRC and the RXT block.

### First beacon received by BALEST

The source packet is `F4MLV-2>APLRG1,WIDE1-1:>LACF3 TEST CAP A`.
The two lines give the direct reception (35 bytes), then the copy
(44 bytes). The capability word `20 24 84 00` and the CRC `06 BF` are
unchanged.

```text
3cff0310822966f0700009802024840006bf3e4c414346332054455354204341502041
3cff0318822966f07000a02b8a8578802024840006bf3e4c4143463320544553542043415020412e481a2481
```

### Moving the asterisk

An earlier hop is simulated in the injected frame. The path goes from
`F4MLV-16*,WIDE2-1` to `F4MLV-16,GENATX*`. The generic function
`hb3.relay` keeps both asterisks. For this case, the check applies the
iGate's path rule, as `hb3_relay_to` allows.

Counting path indices from zero, the incomplete tuple `32 5D 7F 0A` stays
associated with the element at index 0. It is absent from the delivered
text. GENATX adds `2E 48 19 23` at index 1. The final mask is `83`.

### Refusals and size limit

The seven frames have a valid radio CRC. The injected faults are a content
alteration in three contexts (known model, unknown model, unknown
destination), a CRC computed without the `3C FF 03` prefix, the reserved
destination code 126, a forbidden compact `WIDE1-2` and an RXT block
missing its last byte.

For the tested path, replacing `WIDE1-1` with `GENATX*` costs four bytes.
A first tuple and its mask take five more.

| Size received by GENATX | Result observed on BALEST after the relay |
|---:|---|
| 246 bytes | 255 bytes with GENATX's tuple |
| 251 bytes | 255 bytes without an added tuple |
| 252 or 255 bytes | No copy, relay refusal logged on GENATX |

## Two successive relays

For this series, the instrumented bench of the same revision keeps the SF7
profile. BALEST hears the source directly. The test loop lets it process
for relaying only the copy carrying `GENATX*`. F4MLV-2 receives both
copies and allows the bytes to be compared. This selection sets the relay
order.

| Packet | F4MLV-2 | GENATX | BALEST | Final result |
|---|---:|---:|---:|---|
| 03, plain status | 34 | 43 | 51 | Two RXT tuples |
| 03, PPM status | 40 | 49 | 57 | Two RXT tuples |
| 03, APRS message | 41 | 45 | 49 | No RXT tuple |
| 02, native draft 0 | 31 | 40 | 48 | Type 02 kept |
| 01, text | 52 | 59 | 63 | Type 01 kept |

Sizes in bytes, prefix included. For the five packets, the path goes from
`WIDE1-1,WIDE2-1` to `GENATX*,WIDE2-1`, then `GENATX,BALEST*`. The three
type 03 frames keep the protected bytes and their CRC.

Reproducible example of the first status, in transmission order.

```text
3cff0320822966f07000091100b45a3e4c41434633205445535420434841494e2041
3cff0328822966f07000a02b8a85781100b45a3e4c41434633205445535420434841494e204138481a2481
3cff0328822966f07000802b8a8578a00c67ea4c00b45a3e4c41434633205445535420434841494e204138481a245144082283
```

Counting from zero, `38 48 1A 24` stays associated with GENATX at index 0.
BALEST adds `51 44 08 22` at index 1. The mask goes from `81` to `83`.

## Airtime at SF12

F4MLV-2 sends each packet once in each of the three formats, without a
relay, at 434.100 MHz, SF12, BW 125 kHz, CR 4/5. The two other boards
restore the same text for all three formats. The common TNC2 header is
`F4MLV-2>APLRG1,WIDE1-1:`. The information fields are, in table order,

```text
>OK
>LoRa APRS iGate on the hill TEST LACF3
!4251.00N/00135.00E>LoRa APRS iGate on the hill TEST
```

| Packet | Text 01 | Native 02 | LACF 03 | 03 vs 01 | 03 vs 02 |
|---|---:|---:|---:|---:|---:|
| Short status | 29 B · 1,651 ms | 18 B · 1,323 ms | 17 B · 1,323 ms | 19.9 % | ≈ 0 % |
| Long status | 65 B · 2,798 ms | 44 B · 2,143 ms | 35 B · 1,815 ms | 35.1 % | 15.3 % |
| Position with comment | 78 B · 3,290 ms | 47 B · 2,307 ms | 37 B · 1,979 ms | 39.8 % | 14.2 % |

The timer surrounds `radio.transmit()`, channel access excluded. The
percentages use the microsecond measurements. The durations include driver
work. They exceed by 4.3 to 4.9 ms the airtime computed for these nine
lengths with an eight-symbol preamble, an explicit header, the radio CRC
and low data rate optimisation. On this profile, the computation in
microseconds is `32768 × (20.25 + 5 × ceil((8N − 4) / 40))` for N bytes.
The 17- and 18-byte frames use the same number of symbols.

On this TTGO, changing only the SF in the bench updates the low data rate
optimisation register without updating the `ldroEnabled` variable used by
`getTimeOnAir()` in RadioLib 7.6.0. That function's values are therefore
set aside. The complete firmware also configures the bandwidth.

## Complete firmware on BALEST

The 1,953,712-byte TTGO binary of 14 December, without `LACF_RF_TEST`,
received the three formats on the bench SF7 profile. The WebUI offers
**Tx frame format** → **LACF 3.0.0-dev.2 (RF test only)**. The value 3 and
the saved radio settings were read back after a reboot.

- The three packets are restored identically over TCP TNC2 and in
  `/received-packets.json` after decoding the HTML entities.
- An invalid CRC and an unknown model produce no additional entry on
  these two interfaces.
- For GENATX's copy, the four measurements of the TNC2 line and of
  `/rxt.json` agree (−74 dBm, +12.5 dB, −445 Hz, 166 ms).
- In the TNC2-to-radio direction, F4MLV-2 and GENATX receive the bytes
  predicted by the Python reference, including after BALEST reboots.

The HTTP save request timed out on the client side. The check covers the
settings read back and the radio's behaviour after the reboot. Receipt of
the HTTP confirmation response remains to be checked.

## Interoperability with the Tracker codec

The Tracker port `c10b26b9` was built for `ttgo_t_deck_plus_433` and
`ttgo-t-beam-v1_2`. Its adapter, run on a computer, restored the 14,495
TNC2 packets of the corpus. It decodes the 546 valid frames of
`vectors_hb3_v2.txt` and rejects the 51 invalid frames as well as the 537
dev.1 frames of the control files.

F4MLV-2 sent the bytes prepared by this adapter with the escaped
destination `APLVGL` and the four capability bytes. These bytes match the
Python reference. BALEST delivered over TNC2 the direct packet, then the
copy relayed by GENATX. The adapter decoded this copy with its RXT tuple,
then BALEST's radio reply collected separately by F4MLV-2 and GENATX.

Both firmwares share the same C codec. This test uses the Tracker port on
a computer and a TTGO's radio; the physical T-Deck is covered in the next
section.

## Physical T-Deck

F4MLV-7, T-Deck Plus 433, build `2.13.1+dev-LACF3d2` (`7af28164`, with the
local raster map), `Tx frame format` LACF. F4MLV-2 as iGate and GENATX as
relay (mode 2) run the complete firmware `4.0.2RXT-LACF3-dev.2`
(`b5edf0d`), with F4MLV-2 connected to Graywolf over TNC2. Profile
434.100 MHz, SF12, BW 125 kHz, CR 4/5, 20 dBm, boards about one metre
apart. The USB consoles of the three devices are recorded.

| Exchange | LACF frame | Text equivalent | Result |
|---|---:|---:|---|
| F4MLV-2 beacon (`kind=3`) | 59 B | 76 B | Decoded by the T-Deck; station shown on the map |
| T-Deck Mic-E beacon | 36 B | 50 B | Decoded by F4MLV-2 and GENATX, then relayed |
| Graywolf message to the T-Deck | 44 B | 58 B | Shown on the T-Deck, direct then relayed |
| T-Deck ack | 37 B | 51 B | Received by Graywolf, message marked acknowledged |
| T-Deck message to Graywolf | 47 B | 61 B | Received by Graywolf |
| Graywolf ack to the T-Deck | 37 B | 37 B | Received by the T-Deck, retries stopped |

The copy of the T-Deck beacon relayed by GENATX carries GENATX's tuple at
index 0 (`48 3D 36 1E`, mask `81`). The T-Deck receives this copy with its
RXT block. The copies of messages and acks carry no tuple.

Graywolf acknowledges a message received over TNC2 only with the
`-tnc2-autoack` option; without it, neither Graywolf nor F4MLV-2 sends an
ack. With the option, acks follow the reply-ack form (`ackMM}AA`).

The map stayed open from 12:42 to 13:08 UTC with an F4MLV-2 beacon every
two minutes. No reboot was recorded between 12:22 and 13:08 UTC. At each
of the five openings after the first, the map finds 1,968 KB of free PSRAM
after allocating its 2,304 KB; free DRAM before opening stays between
102,203 and 102,787 bytes, largest block 31,744 bytes. The first opening
left 2,362 KB of PSRAM and 109,979 bytes of DRAM; this gap did not recur
in the following cycles.

Limits of this series. A T-Deck message sent during GENATX's beacon was
not received; the Tracker transmits without waiting for a free channel.
An ack sent by F4MLV-2 was not received by the T-Deck, with no collision
visible in the consoles; the next retry succeeded. The ack display on the
T-Deck and dropping an already acknowledged reply-ack number were checked
with a test build that adds fix `bea75b75` (branch `fix/message-ack`) to
the build above. The Tracker's repeater was not enabled.

## Scope

The three boards are in direct range on the bench. These series measure
neither losses in operation, nor sensor accuracy, nor average airtime on a
network. Relay selection, hourly renewal of the capabilities, external
services and QRP Labs boards remain to be evaluated under operating
conditions.

[Computer checks and build of 14 December (French)](../2026-12-14/LACF_3_DEV2_fr.md)
