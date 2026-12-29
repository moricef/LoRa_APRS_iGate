# First firmware update over LoRa, on one page

[Français](LORA_OTA_OPERATOR_fr.md) · [English PDF](LORA_OTA_OPERATOR.pdf) · Full manual: [Graywolf radio OTA guide](https://github.com/moricef/graywolf/blob/feature/rf-test/docs/handbook/Graywolf_radio_OTA_en.pdf)

This page covers one station heard directly by the USB board, without a relay.

## Before you start

1. The USB board and the station already run an OTA firmware (4.0.2RXT-OTA2.2 or later).
2. A signed command to the station works in Graywolf. If not, see [Control an iGate](https://github.com/moricef/graywolf/blob/feature/rf-test/docs/handbook/Graywolf_authenticated_control_en.pdf).
3. Eco mode is off. Otherwise send `EM=OFF` and wait for the restart.
4. Download the file for the station's board from the [releases](https://github.com/moricef/LoRa_APRS_iGate/releases): the one ending in `-app.bin`, never `-full.bin`.

## Settings, once per station

Open the station's conversation in **Messages**, then ⚡, **Update firmware over LoRa**, **View / edit radio settings**.

| Setting | Value |
|---|---|
| Target board | The exact board of the station |
| Controller USB port | The board connected to this computer |
| Relay | Empty |
| Service profile | The usual APRS frequency and settings of the station |
| Temporary transfer profile | A free frequency away from the APRS channel, allowed by your licence; BW500, SF7, CR4/5 to begin with |

SF5 is faster but needs a strong link and SX126x radios at both ends; a TTGO board does not support it. Click **Save OTA settings**.

## Update

1. Select the `-app.bin` file and enter the version it will report, for example `4.0.2RXT-OTA2.11`.
2. If Graywolf shows **Send unsigned**, tick it as long as the station does not have your signing key.
3. Click **Check preparation** and wait for *Route checked; no firmware transferred*.
4. Click **Update firmware**. Leave Graywolf and the USB board on. The update is finished when the window shows that the new version is confirmed and verified, not at 100 %.

## If it stops

Nothing is lost: the station keeps what it received and still runs its old firmware. Wait 65 seconds, select **the same file**, leave **Discard** unticked and start again. If the link keeps dropping, raise the SF of the transfer profile or change its frequency.

If it fails again, send the `transfer.jsonl` file of the attempt, and only that file.

## Afterwards: the signing key (optional)

It lets a station refuse any image that you have not signed. Create it once in Graywolf (**Operator signing key**) and export its backup. Then, for each station on OTA2.4 or later: ⚡, **Remote settings**, **Install signing key**. The fingerprint must be the same on both sides. You never have to type the key.
