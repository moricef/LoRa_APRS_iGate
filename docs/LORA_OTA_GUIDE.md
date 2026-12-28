# Flashing a target over LoRa: operator guide

[English PDF](LORA_OTA_GUIDE.pdf) · [PDF français](LORA_OTA_GUIDE_fr.pdf)

[Français](LORA_OTA_GUIDE_fr.md)

> **Graywolf is now the reference controller** for radio updates: signed
> images, served updates, image depot and progress reports. See its
> [radio OTA guide](https://github.com/moricef/graywolf/blob/7cac73b8/docs/handbook/Graywolf_radio_OTA_en.pdf). The `send_integrated.py` client described
> here sends no signed manifest: a station that requires signed images
> refuses it.

For experimental branch `experiment/lora-ota`, checked against
`tools/lora_ota/send_integrated.py`. These examples cover the TTGO LoRa32
V2.1 / SX1278 bench, not every board available in the public Web Flasher.

**The full-transfer command sends the image, verifies it, activates it and
confirms its boot automatically. It does not pause for operator approval
between these steps.**

## 1. Prerequisites

```text
PC -- USB -- radio bridge -- LoRa -- target
                         or
PC -- USB -- radio bridge -- LoRa -- relay -- LoRa -- target
```

| Device | Required role and setup |
|---|---|
| USB controller | Unified OTA-capable iGate firmware, connected to the PC at 921600 baud. It retains normal iGate functions. |
| Target | The same unified OTA-capable iGate firmware, two application slots and a rollback-compatible bootloader, provisioned REMOTE_AUTH key and controller callsign. |
| Optional relay | The same unified OTA-capable iGate firmware, with a provisioned relay role and route. The target must also be configured for this relay. |
| Image | Application `firmware.bin` compatible with the board and small enough for its inactive slot. It must retain RF OTA and deferred boot confirmation. |

RF transfer updates neither the bootloader nor the partition table. Initial
installation requires prior access to the board. During transfer, the client
opens only the bridge USB port: no target USB or Wi-Fi connection is used.

Binary source, target and relay identities are limited to **eight characters**.
`--target` is the configured **Callsign-SSID**, such as `F4MLV-15`, even when
the board uses the tactical APRS identity `GENATX`.

Relaying requires two separate keys: the target key for end-to-end
authentication, and a transport key shared by controller, relay and target.
Each is 32 bytes, represented as 43 unpadded base64url characters.

### P2 partition tables under bench test

The standard `-ota` builds keep the legacy table. Build
`ttgo-lora32-v21-ota-p2`, `heltec_wifi_lora_32_V3_2-ota-p2` or
`QRPLabs_LightGateway_Plus_1_0-ota-p2` for P2. Both [CSV tables](../tools/lora_ota/partitions/)
keep NVS and `otadata` in place. Limits apply to the entire `firmware.bin`.

| Board | app0 / app1 start | Application limit | Patch reserve | Internal depot |
|---|---|---:|---|---|
| TTGO 4 MiB | `0x10000` / `0x1e0000` | 1,900,544 bytes | 224 KiB | None |
| Heltec and QRP Labs 8 MiB | `0x10000` / `0x1f0000` | 1,966,080 bytes | 2 × 128 KiB | 2 × 1,920 KiB |

On 8 MiB boards both depot starts stay at `0x400000` and `0x600000`.
The last 128 KiB of each former slot become two separate regions,
`delta0` and `delta1`. Check that every stored image and checkpoint
fits in 1,920 KiB before migrating. There is
no space for a third full-size depot image alongside both apps.

From OTA2.6 on, a station can install a signed patch created and
sent by Graywolf. The TTGO keeps it in `delta0`, which requires table P2. The
8 MiB boards use an image depot slot with the original table: `delta0` and
`delta1` are not used there. The web flasher installs the original table:
a TTGO flashed that way is updated with complete images. OTA2.4 cannot apply a
patch. See the tests (in French) on
[Heltec V3.2](tests/2026-12-25/DELTA_APPLICATION_fr.md) and on
[TTGO through a relay](tests/2026-12-25/DELTA_RELAIS_fr.md), and the
[OTA2.6 installation from Graywolf](tests/2026-12-25/DELTA_FENETRE_OTA26_fr.md).

From OTA2.8 on, two to four stations can receive together a complete image
sent only once. They must hear the controller directly, without a relay, and
share the same OTA radio settings. The controller sends 32 blocks, asks each
station which ones it misses, then sends parity frames that serve all of them.
Each station then checks the signed digest, and is activated and confirmed
separately. See the [test with two stations](tests/2026-12-26/DIFFUSION_GROUPE_fr.md)
(in French).

On TTGO, SPIFFS shrinks from 128 to 64 KiB and the core dump area from
64 to 32 KiB. Large crash dumps may no longer fit. The microSD slot uses
a separate SPI bus. A future depot would need to share the lock in
`sd_utils.cpp` with APRS logging, reserve log space, verify images after
reopening and invalidate entries on card removal or replacement. The
current firmware uses the card for logging only.

#### Planning a one-time local migration

1. On the bench, identify the board, physical flash size, partition table
   and running app. Finish any pending updates or configuration changes.
   Make and verify a full private flash backup. Keep USB recovery available.
2. On TTGO with `min_spiffs`, run
   `python3 tools/lora_ota/repack_ttgo_spiffs.py backup.bin spiffs-p2.bin`
   offline. It compares all files after extraction and refuses unexpected
   files. Allow space for a second configuration copy during radio rollback.
   SPIFFS stays in place on 8 MiB boards.
3. During one USB visit, install the matching table at `0x8000`, the app
   at the **P2** address selected by `otadata` and, on TTGO, the rebuilt
   SPIFFS at `0x3e8000`. Keep the compatible bootloader, NVS and boot
   selection. TTGO app1 moves. Install and test a valid application in
   each slot before relying on rollback.
4. Verify `[RFOTA] Layout=P2`, capacities, identity, keys and radio profile.
   Check the running and boot addresses and SHA-256 via HELLO. Sending
   an app over LoRa cannot migrate a table. Check the actual image size
   before signing because Graywolf's generic limit exceeds the TTGO P2 limit.

See the [bench results and limits](tests/2026-12-24/PARTITIONS_P2_fr.md).
Only consider accessible sites after bench validation of the relevant board.

## 2. Prepare the workstation and files

The [Web Flasher](index.html) publishes the three unified OTA variants and a
[Python client download](firmware/lora-ota-client.zip). The TTGO/SX1278 full
cycle has been tested on hardware, and so has the
[Heltec V3.2 cycle over a direct link](tests/2026-12-25/OTA_HELTEC_fr.md)
(report in French). The QRP Labs port is compiled but still needs bench
validation on its own hardware before remote deployment.
Select the target in every client command: `--board-id 0x54474732` for TTGO
(default), `--board-id 0x484C5633` for Heltec V3.2, or
`--board-id 0x51524C50` for QRP Labs LightGateway Plus 1.0. This identifies
the target, not the controller or relay. Use the matching application image.

Use a persistent checkout already on `experiment/lora-ota`. Check its state
before switching branches or replacing files. Commands require Bash or Zsh,
PlatformIO, Python 3 and PySerial.

```bash
git status --short --branch
git log -3 --oneline
python3 -c 'import serial; print(serial.__version__)'
python3 tools/lora_ota/send_integrated.py --help
```

Set paths and identities. Replace the placeholder ports. For an already
provisioned chain, reuse its existing key and counter files.

```bash
export OTA_BRIDGE='/dev/serial/by-id/BRIDGE_PORT'
export OTA_SOURCE='F4MLV-2'
export OTA_TARGET='F4MLV-15'
export OTA_VIA='F4MLV-10'
export OTA_PRIVATE='docs/local/ota'
export OTA_KEY="$OTA_PRIVATE/target.key"
export OTA_ROUTE_KEY="$OTA_PRIVATE/route.key"
export OTA_COUNTER="$OTA_PRIVATE/F4MLV-2--F4MLV-15.counter"
export OTA_PROFILES="$OTA_PRIVATE/profiles.json"
export OTA_IMAGE='.pio/build/ttgo-lora32-v21-ota/firmware.bin'
export OTA_RUN="logs/radio-ota-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$OTA_PRIVATE" "$OTA_RUN"
chmod 700 "$OTA_PRIVATE" "$OTA_RUN"
```

Keep private files and logs out of publication. Retain the same counter file
across runs for this controller/target pair. Use a new log path for every
launch: the client opens its log in write mode.

### Keys: initial provisioning only

**Skip this block** when keys are already installed. It refuses to overwrite
an existing key file and does not print key material.

```bash
python3 - <<'PY'
import os, secrets, base64
from pathlib import Path
for name in ('OTA_KEY', 'OTA_ROUTE_KEY'):
    path = Path(os.environ[name])
    key = base64.urlsafe_b64encode(secrets.token_bytes(32)).rstrip(b'=')
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'wb') as out:
        out.write(key)
PY
```

### Operator signing keys on the station

Firmware from pre-release `fw-ota2.3-20261215` or later checks images signed
with the operator's Ed25519 key. Keys are installed locally, or over LoRa
with firmware from the `experiment/lora-ota` branch from commit `c1e340c` on
(see section 10, *Settings and keys over LoRa*):

- **WebUI**, *Operator signing keys (radio updates)* (*Radio update signing keys* up to OTA2.10): enter the key id and the
  43-character public key copied with **Copy public key** in Graywolf, then
  **Save key**. Check that the fingerprint shown matches the one Graywolf
  shows. Two slots allow a key change.
- **USB console**: `OTASIGNKEY <1|2> <id> <public key>`,
  `OTASIGNKEY <1|2> CLEAR`, and `OTASIGN?` for the policy, key ids and
  fingerprints.

*Require an operator-signed image for every radio update* (console:
`OTASIGNREQUIRE ON|OFF`) makes the station refuse unsigned transfers;
without it, unsigned images are still accepted. Signing settings reported as
unreadable block every radio update until they are saved again. Keep the
backup exported from Graywolf: if the private key is lost, a new public key
must be installed on every station, locally or over LoRa.

### Radio profiles

Copy the example only if no profile file exists yet:

```bash
test -e "$OTA_PROFILES" || cp tools/lora_ota/radio-profiles.example.json "$OTA_PROFILES"
python3 -m json.tool "$OTA_PROFILES"
```

`normal` must match settings **already saved on the target and relay**.
The repository example uses 434.100 MHz/BW125/SF12/CR4/5/2 dBm, the bench
profile, not the normal 433.775 MHz network profile. `transfer` is the
temporary profile: 434.550 MHz/BW250/SF8/CR4/6/3 dBm in this example.

Frequency and bandwidth are in Hz, SF is an integer, `coding_rate` is the
denominator in 4/CR, and `power_dbm` is requested power. The client sends
this profile over RF and configures the bridge. Do not send `OTA=FAST`
manually before launching it.

## 3. Initial installation, only when needed

**Skip this section for boards already running the unified OTA-capable iGate
firmware.** Do not reflash them between passes of the same campaign.

Build the unified OTA-capable iGate firmware:

```bash
pio run \
  -e ttgo-lora32-v21-ota \
  -e heltec_wifi_lora_32_V3_2-ota \
  -e QRPLabs_LightGateway_Plus_1_0-ota
```

Each board necessarily has its own binary, but all three variants provide the
same USB controller, relay and target roles. Configure the radio role on each
station; no dedicated bridge or relay firmware is required. The `-ota-a`,
`-ota-b`, `-ota-relay` variants and `bridge_fast` now remain only for
reproducing historical tests.

For a TTGO with 4 MiB flash, back up the entire flash before USB installation,
using the actual target port:

```bash
export OTA_TARGET_USB='/dev/serial/by-id/TARGET_USB_PORT'
esptool.py --chip esp32 --port "$OTA_TARGET_USB" --baud 921600 read_flash 0 0x400000 "$OTA_RUN/target-before.bin"
sha256sum "$OTA_RUN/target-before.bin" > "$OTA_RUN/target-before.sha256"
```

Also back up configurations and any other board receiving the unified
OTA-capable iGate firmware for the first time. Flash sizes and offsets must
be checked for other hardware.

Install the initial target firmware:

```bash
pio run -e ttgo-lora32-v21-ota -t upload --upload-port "$OTA_TARGET_USB"
```

USB installation also writes the variant's startup and partition artifacts.
Check compatibility with the existing layout first. Tested boards used two
1,966,080-byte application slots.

Before disabling network access, provision the target's remote-control key,
controller callsign and OTA route key through its WebUI. Do not change these
keys on an already prepared target. Wi-Fi or AP shutdown is a normal station
setting, not a special firmware variant. Opening its USB port can reset it;
do not open it during a transfer.

### Adding a relay

The relay uses the same OTA-capable iGate image. Install the same OTA route
key in the relay and target WebUIs, then send these authenticated APRS
commands from Graywolf:

```text
to F4MLV-10: OTA=RELAY,F4MLV-15
to F4MLV-15: OTA=VIA,F4MLV-10
```

Read both roles back with `OTA=ROUTE?`. These commands persist the route without
replacing normal radio settings. This target now requires its relay: removing
`--via` does not turn it into a direct target.

## 4. Build the image to transfer

This builds locally and does not flash any board:

```bash
pio run -e ttgo-lora32-v21-ota
test -s "$OTA_IMAGE"
sha256sum "$OTA_IMAGE" | tee "$OTA_RUN/image.sha256"
```

Send **firmware.bin**, not a merged flash image, bootloader or SPIFFS image.
Keep this exact file for resumption. A valid ESP32 image header alone does
not establish compatibility: the application must provide the expected
RF OTA and confirmation services.

## 5. Run a complete transfer through one relay

Close monitors using the bridge port. Target and relay must initially
listen on the JSON `normal` profile.

**This command activates and confirms the received image automatically.**

```bash
python3 tools/lora_ota/send_integrated.py \
  --bridge "$OTA_BRIDGE" \
  --source "$OTA_SOURCE" --target "$OTA_TARGET" \
  --key-file "$OTA_KEY" --counter-file "$OTA_COUNTER" \
  --via "$OTA_VIA" --route-key-file "$OTA_ROUTE_KEY" \
  --negotiate-profile --radio-profiles "$OTA_PROFILES" \
  --windowed --block-size 128 \
  --image "$OTA_IMAGE" --log "$OTA_RUN/transfer.jsonl"
```

For a transport trial that must not boot the new firmware, add
`--no-activate`. The client transfers and verifies the whole image, returns to
the normal radio profile, records `verified_not_activated`, and exits without
sending `WINDOW_ACTIVATE`. The image remains in the inactive partition.

Add `--require-offline` only if the target's Wi-Fi and AP are already
disabled. The client checks this before and after updating; it does not
disable them itself.

Since the decision of 14 November 2026, 128 bytes is the default. It produced
the best median in the repeated measurements of 8 November on this setup.
The complete cycles of 13 and 14 November still used 160 bytes: they validate
transport and activation, not the default block size. Explicit routed sizes
range from 32 to 175 bytes.

## 6. Direct variant

For a target configured without a relay, omit `--via` and `--route-key-file`.
This is the historical direct mode, acknowledging each block:

```bash
python3 tools/lora_ota/send_integrated.py \
  --bridge "$OTA_BRIDGE" \
  --source "$OTA_SOURCE" --target "$OTA_TARGET" \
  --key-file "$OTA_KEY" --counter-file "$OTA_COUNTER" \
  --negotiate-profile --radio-profiles "$OTA_PROFILES" \
  --image "$OTA_IMAGE" --log "$OTA_RUN/direct.jsonl"
```

It uses 204-byte blocks. Direct window mode is also available by adding
`--windowed --block-size 128`; hardware trials of the direct window extension
verified 8 KiB samples. `--block-size` does not change the historical mode
without windows.

## 7. Check actual completion

The client performs authenticated HELLO, profile negotiation, transfer,
whole-image verification, return to the normal radio profile, activation,
reboot, new partition and SHA-256 checks, and CONFIRM. The target checks
the image again for confirmation.

If the `RETURN_NORMAL` acknowledgement is missing, the client switches its
local radio back, waits for the temporary lease plus five seconds, then opens
a new session with HELLO before requesting STATUS. It does not reuse the nonce
from the expired session.

```bash
python3 - "$OTA_RUN/transfer.jsonl" <<'PY'
import json, sys
rows = [json.loads(line) for line in open(sys.argv[1])]
for row in rows:
    if row.get('event') in ('image', 'verified', 'normal_profile_confirmed',
                            'boot_pending_confirmation', 'radio_confirmed'):
        print(json.dumps(row, indent=2))
assert any(row.get('event') == 'radio_confirmed' for row in rows), 'Missing radio confirmation'
PY
```

An APRS ACK, a completed page or a byte counter reaching the image size
is insufficient. Complete success includes verification and confirmation
of the new boot, with a clean program exit. CONFIRM validates the RF boot
and image hash, not every application sensor and service.

`block_bench.py` is a separate tool that verifies 8 or 64 KiB prefixes
without activation. It does not replace complete-image validation.

## 8. Resume after interruption

Stop the failed sender and allow the RF inactivity lease to expire, up to
60 seconds after last activity, plus a small margin. Reuse the same keys,
counter file and **exact image file**.

With `--windowed`, rerun the command with a **new log file**. WINDOW_START
recovers the target's durable checkpoint: complete pages remain, while
the partial page is sent again. After a relay reset, the controller refills
its lost cache. Do not add `--resume-log`: it is incompatible with window
mode and with profile negotiation.

A different manifest from a retained transfer causes BUSY. Resume the old
image or explicitly discard it with ABORT before sending a new one.

## 9. Status, explicit abort and manual confirmation

The following block uses the previous variables on the normal profile.
For direct operation, make `OTA_VIA` empty; otherwise retain the provisioned
relay. No transfer process may be using the bridge port.

```bash
export OTA_ACTION='status'
python3 - <<'PY'
import os, sys, json, base64, hashlib
from pathlib import Path
sys.path.insert(0, 'tools/lora_ota')
from send_integrated import Client, STATUS, ABORT, CONFIRM, printable
from radio_profiles import load_profiles
from route_transport import RouteTransport
action = os.environ['OTA_ACTION']
assert action in ('status', 'abort', 'confirm')
key = base64.urlsafe_b64decode(Path(os.environ['OTA_KEY']).read_text().strip() + '=')
expected = hashlib.sha256(Path(os.environ['OTA_IMAGE']).read_bytes()).digest() if action == 'confirm' else None
c = Client(os.environ['OTA_BRIDGE'], key, os.environ['OTA_SOURCE'].encode(),
           os.environ['OTA_TARGET'].encode(), Path(os.environ['OTA_COUNTER']), lambda *a, **k: None)
try:
    if os.environ.get('OTA_VIA'):
        hop_key = base64.urlsafe_b64decode(Path(os.environ['OTA_ROUTE_KEY']).read_text().strip() + '=')
        c.route = RouteTransport(hop_key, c.source, c.target, os.environ['OTA_VIA'].encode())
    c.set_radio_profiles(load_profiles(Path(os.environ['OTA_PROFILES'])))
    c.enable_profiles()
    print(json.dumps(printable(c.hello(attempts=3)), indent=2))
    op = STATUS if action == 'status' else ABORT if action == 'abort' else CONFIRM
    reply = c.request(op, 0, expected or b'', attempts=3)
    print(json.dumps(printable(reply), indent=2))
finally:
    c.close()
PY
```

- `status` opens an authenticated session and reads status without deleting
  the checkpoint. The session is then left to expire.
- `abort`: set `OTA_ACTION` to `abort` and rerun the block. This explicitly
  discards the checkpoint and closes the session; it does not reinstall
  the previous firmware.
- `confirm`: set `OTA_ACTION` to `confirm`, with `OTA_IMAGE` pointing to the
  expected file. Use only if activation happened but the client stopped
  before confirmation, while the target still awaits it. The confirmation
  window is 180 seconds from setup start; without confirmation, firmware
  requests rollback. The startup watchdog can also trigger an earlier rollback.

## 10. APRS commands from Graywolf

Send these as authenticated commands to the correct station, through an
operational APRS radio. The unified firmware retains the usual TNC2 interface
used by Graywolf.

| Command to sign | Effect |
|---|---|
| `OTA=?` | OTA state, arming and prepared temporary profile |
| `OTA=PROFILE,434550000,250000,8,6,3` | Prepare the profile in RAM; no switch yet |
| `OTA=FAST,30` | Switch two seconds after the reply, with a 30-second inactivity lease |
| `OTA=NORMAL` | Reply on the current profile, then return to the normal profile |
| `OTA=ROUTE?` | Report the saved OTA role and route |
| `OTA=RELAY,F4MLV-15` | Configure the addressed station as the relay towards `F4MLV-15` |
| `OTA=RELAY,F4MLV-15,<previous>,<next>` | Relay of a chain: `<previous>` is the controller or the relay before it, `<next>` the relay after it or the target; answers `OTA ROUTE RELAY C>T FROM <previous> TO <next> KEY=1` (firmware `4.0.2RXT-OTA2.2` or later) |
| `OTA=VIA,F4MLV-10` | Configure the addressed station as a target reached through `F4MLV-10` |
| `OTA=ROUTE,OFF` | Remove this station's OTA role and route |

After FAST, the controlling radio must also use the temporary profile to
reach the station. Graywolf does not configure it automatically. These
commands neither carry firmware nor coordinate multiple relays: the binary
client handles the transfer cycle. Do not manually switch FAST before
launching it.

### Settings and keys over LoRa

From commit `c1e340c` of `experiment/lora-ota`, the station accepts two more
families of commands. They must be signed and received over LoRa: an
unsigned command, or one received from APRS-IS, gets `AUTH REQUIRED`. In
Graywolf, the **Remote settings** part of the conversation's ⚡ drawer sends
them without typing them.

| Command to sign | Effect |
|---|---|
| `CFG=<setting>,?` | Reads a setting; answer `<setting>=<value>` |
| `CFG=<setting>,<value>` | Changes a setting in memory |
| `CFG=<setting>+,<more>` | Appends to a text too long for one message |
| `CFG=<setting>,?<position>` | Reads a long text from this position |
| `CFG=CONFIRM` | Confirms a radio link change after the restart |
| `COMMIT` | Saves the settings |
| `KEY=<slot>,<id>,A,<22 characters>` then `KEY=<slot>,<id>,B,<21 characters>` | Installs a signing public key in two messages; a key already in the slot is replaced |
| `KEY=<slot>,CLEAR` | Removes a key, except the last one while signatures are required |
| `KEY=REQUIRED,1` or `KEY=REQUIRED,0` | Makes signed images mandatory or optional; `1` is refused without a key |
| `KEY=?` | Installed keys, fingerprints and signature policy |

`<slot>` is 1 or 2. `<setting>` is the WebUI field name, for example `lora.txFormat` or
`beacon.comment`, case ignored. The part after the last dot is enough when
only one setting has it (`TXFORMAT`). The station accepts 80 settings, each
with its type and range; it answers `CFG UNKNOWN`, `CFG RANGE`, `CFG VALUE`,
`CFG LENGTH` or `CFG SYNTAX` on an error. A frequency outside the range of
the radio chip is refused with `CFG RANGE`. A battery setting that would put
the station to sleep at the measured voltage is refused with
`CFG REFUSED, STATION WOULD SLEEP`. Text keeps its case and spaces.
For a long text, the answer gives its length and FNV-1a fingerprint instead
of the value.

Not reachable over LoRa: passwords and credentials (APRS-IS passcode, MQTT,
WebUI, OTA, Wi-Fi), Wi-Fi networks, the callsign, the remote management
settings, `lora.txActive` (use `TX=`) and `lora.rxActive`, whose switch-off
would stop every LoRa command.

**Radio link settings** (frequencies, spreading factor, bandwidth, coding
rate, power): the value is held while the station keeps running on the old
one. `COMMIT` saves it with a copy of the previous configuration (answer
`New Config Saved, radio link after RESTART`), and `RESTART` applies it. Then
send `CFG=CONFIRM` within 10 minutes, on the new radio settings: without
confirmation the station restores the previous configuration by itself and
restarts. If the copy fails, `COMMIT` saves nothing and answers
`CFG BACKUP FAILED, NOT SAVED`.

Validated on the bench on 23 and 24 December 2026: settings, text in several
messages, keys, confirmation, and automatic return after a frequency change
that cut the link. Only some of the 80 settings were tried over the radio.

## 11. Troubleshooting and limits

| Symptom | Check |
|---|---|
| No HELLO | Bridge port, key, identities of at most eight characters, normal profile, route role and board availability |
| BUSY at start | Pending boot confirmation or retained manifest for another image; do not discard checkpoints automatically |
| Rejected profile | Compatibility of every radio and burst duration below the lease; the SX1278 bridge does not support SF5/SF6 |
| `--require-offline` fails | Target Wi-Fi/AP is still active; this option checks rather than configures it |
| Missing activation ACK | Check the new boot: the ACK may be lost around reset |
| Previous firmware returns | Check boot logs, hash and reception of CONFIRM |

Do not use `--fault-checks` or `--exercise-*` for ordinary updates: they inject
losses, resets or rollbacks. The transfer client does not restore board
backups. Returning to the **normal radio profile** and restoring **previous
firmware** are different operations.

Keep boards on the bench throughout a block-size campaign. A temporary
management disconnect does not justify reflashing them. Relay HTTP access
is used for diagnosis/provisioning; `send_integrated.py` does not require
it to send blocks.

References: [protocol and integration](proposals/LORA_OTA_BENCH_fr.md),
[hardware results](tests/2026-11-01/OTA_BLOCK_SIZES.md),
[block-size comparison](proposals/LORA_OTA_BLOCK_BENCH.md).

### Setting the radio from the USB console

From OTA2.6 on, the USB console at 115200 bit/s reads and sets the radio
profile of the connected board. Graywolf's **Settings → TNC2 → Local radio**
panel sends these commands. The board's callsign is required:

| Command | Effect |
|---|---|
| `LOCALRADIO <callsign> ?` | Answers `LOCALRADIO <callsign> <RX SF> <TX SF> <min SF> <max SF> <RX Hz> <TX Hz> <RX CR> <TX CR>` |
| `LOCALRADIO <callsign> <RX SF> <TX SF> <RX Hz> <TX Hz> <RX CR> <TX CR>` | Saves the profile and restarts; CR is 5 to 8 for 4/5 to 4/8 |
| `LOCALSF <callsign> ?` | Answers `LOCALSF <callsign> <RX SF> <TX SF> <min SF> <max SF>` |
| `LOCALSF <callsign> <RX SF> <TX SF>` | Saves both spreading factors and restarts |

Bandwidth and power do not change. Possible answers: `RESTARTING`,
`WRONG_STATION`, `INVALID_SF`, `INVALID_PROFILE`, `SAVE_FAILED`, and `BUSY`
during an OTA operation or while a radio change awaits confirmation.
Different RX and TX frequencies must be at least 125 kHz apart: otherwise the
firmware resets the transmit frequency to the receive frequency at startup.
Graywolf refuses such a spacing; the USB command does not.

### Tracing HELLO through one relay

Use builds with HELLO tracing on both the relay and the target. This
requires OTA2.6 or later. Open both USB consoles at
115200 bit/s and wait for startup to finish. Capture the `[RFROUTE]` and
`[RFOTA] HELLO` lines while running **Check preparation** in Graywolf.
Find the `offset` of the `rf_tx` event with `op=6` in the transfer log.
Retries of the same HELLO keep this number.

| Where to match the offset | Expected trace | What it establishes |
|---|---|---|
| Relay | `phase=0 request forward:down` | The relay retransmitted the request. |
| Target | `phase=1 request deliver` | The target passed the request to its OTA handler. |
| Target | `status=0 reply=sent` | The target accepted the request and sent a reply. Status 5 means busy. |
| Relay | `phase=2 reply forward:up` | The relay retransmitted the reply to the controller. |

A successful transmission does not prove reception at the next hop.
The target may also overhear and ignore phases 0 and 3. Check the last
observed step and any reason given. `drop:route-auth` refers to the hop
envelope, `drop:command-auth` to the command for the target and
`drop:counter` to a counter at or below the last accepted value. An
unreadable frame may leave no trace. Keep timestamps for both captures.

## Coordination across service profiles

The unified firmware `4.0.2RXT-OTA2.2` includes coordination v1 for the
controller, relay and target roles; earlier OTA images do not. The Python
client described above does not orchestrate it; Graywolf's native Go engine
does.

The controller and relay share one service profile; the target can have a
different one. An authenticated agreement moves the relay temporarily to the
target's profile. Fast transfer returns to that rendezvous for activation and
confirmation, not straight to the relay's own service. Final closure restores
and checks the original relay and controller service without rewriting Config.

The independent rendezvous lease expires after 60 seconds without a fresh
authenticated keepalive, and after two hours absolutely. Relay keepalives do
not confirm the target or prevent its rollback. Dedicated release preserves
durable image pages, unlike ABORT. A challenge-correlated HMAC state query does
not open a session. Capability checks reject older firmware before moving a
remote radio.

Local checks: `make test-ota-rendezvous` and Graywolf's `pkg/radioota` tests.
The firmware must initially be installed on the participating devices.

Bench run of 14-15 November 2026: three TTGO LoRa32 V2.1, controller and relay
on 433.775 MHz, target on 434.100 MHz, transfer on 434.500 MHz / BW500 / SF7 /
9 dBm, about 28 dB observed difference on the relay-to-target link. A
1,785,408-byte image in 128-byte blocks, resumed the next day from its durable
point, five link losses recovered automatically, activation, radio
confirmation and fresh-session readback succeeded; relay and controller were
read back on their original service. One bench run through one relay: no
field validation, no Heltec or QRP Labs hardware run. On 25 December 2026, a
Heltec V3.2 completed the
[full cycle over a direct link](tests/2026-12-25/OTA_HELTEC_fr.md).
