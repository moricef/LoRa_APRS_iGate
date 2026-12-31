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


#include <Arduino.h>
#include <esp_ipc.h>

#if !CONFIG_FREERTOS_UNICORE

// attachInterrupt() installs the GPIO interrupt service with
// esp_ipc_call_blocking(), even when it is called on the core that must do the
// work. The system then runs it in its "ipc" task, whose stack is only 1024
// bytes in the Arduino libraries: a timer or Wi-Fi interrupt at that moment
// overflows it and the board restarts. Harmless on an ordinary boot, this
// cancels an update waiting for its confirmation (GENATX, 31 December 2026).
// Run the function in the calling task, whose stack is much larger, when that
// task is bound to the requested core. platformio.ini wraps the symbol
// (-Wl,--wrap), so that the driver library uses this version too.
extern "C" {
    esp_err_t __real_esp_ipc_call_blocking(uint32_t core, esp_ipc_func_t function, void* argument);

    esp_err_t __wrap_esp_ipc_call_blocking(uint32_t core, esp_ipc_func_t function, void* argument) {
        if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING && !xPortInIsrContext() &&
            xTaskGetAffinity(nullptr) == static_cast<BaseType_t>(core)) {
            function(argument);
            return ESP_OK;
        }
        return __real_esp_ipc_call_blocking(core, function, argument);
    }
}

#endif
