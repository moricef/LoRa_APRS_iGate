/* Copyright (C) 2026 Ricardo Guzman - CA2RXU
 *
 * This file is part of LoRa APRS iGate.
 *
 * LoRa APRS iGate is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * LoRa APRS iGate is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS iGate. If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef BOARD_PINOUT_H_
#define BOARD_PINOUT_H_
    // Pins and switch logic from the LilyGO T-Beam 1W documentation (SX1262 module).
    #define HAS_SX1262
    #define HAS_1W_LORA                     // the configured power is the SX1262 one: the module adds about 12 dB
    #define RADIO_MAX_POWER         18      // 18 dBm + 12 dB = 1 W
    #define HAS_TCXO
    #define RADIO_DIO2_RF_SWITCH            // DIO2 drives the PA, RADIO_RXEN the receive amplifier
    #define RADIO_VCC_PIN           40
    #define RADIO_SCLK_PIN          13
    #define RADIO_MISO_PIN          12
    #define RADIO_MOSI_PIN          11
    #define RADIO_CS_PIN            15
    #define RADIO_RST_PIN           3
    #define RADIO_DIO1_PIN          1
    #define RADIO_BUSY_PIN          38
    #define RADIO_RXEN              21
    #define RADIO_WAKEUP_PIN        RADIO_DIO1_PIN
    #define GPIO_WAKEUP_PIN         GPIO_SEL_1
    #define SPI_SHARED_CS_PIN       10      // SD card on the radio bus: keep it deselected
    #define USE_WIRE_WITH_OLED_PINS
    #define HAS_DISPLAY
    #define HAS_SH1106
    #undef  OLED_SDA
    #undef  OLED_SCL
    #undef  OLED_RST
    #define OLED_SDA                8
    #define OLED_SCL                9
    #define OLED_RST                -1
    #define HAS_GPS
    #define GPS_RX                  6
    #define GPS_TX                  5
    #define GPS_PPS_PIN             7
    #define GPS_WAKEUP_PIN          16      // HIGH keeps the L76K awake
    #define FAN_PIN                 41
    #define TEMP_PIN                14      // probe near the power amplifier
    #define INTERNAL_LED_PIN        18
    #define BUTTON_PIN              0
    #define BATTERY_PIN             4
    #define BATTERY_DIVIDER         2.9333  // 7.4 V pack, NP-F550 or NP-F970
#endif
