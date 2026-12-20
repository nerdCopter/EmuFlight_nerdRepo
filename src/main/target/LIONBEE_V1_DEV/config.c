/*
 * This file is part of Cleanflight and Betaflight.
 *
 * Cleanflight and Betaflight are free software. You can redistribute
 * this software and/or modify this software under the terms of the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * Cleanflight and Betaflight are distributed in the hope that they
 * will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#ifdef USE_TARGET_CONFIG

#include "common/maths.h"

#include "fc/rc_modes.h"

#include "interface/msp_box.h"

#include "pg/rx_spi_expresslrs.h"

#include "flight/failsafe.h"
#include "flight/gps_rescue.h"

#include "io/gps.h"
#include "io/ledstrip.h"
#include "io/serial.h"
#include "io/vtx.h"

#include "drivers/vtx_rtc6705.h"

#include "config_helper.h"

static targetSerialPortFunction_t targetSerialPortFunction[] = {
    { SERIAL_PORT_UART5, FUNCTION_GPS },
};

// Source: betaflight/config configs/NEBD/LIONBEE_V1_DEV/config.c. Runs on a config reset only.
void targetConfiguration(void)
{
    targetSerialPortFunctionConfig(targetSerialPortFunction, ARRAYLEN(targetSerialPortFunction));
#ifdef USE_LED_STRIP
    // Four GPS-status LEDs on one row.
    parseLedStripConfig(0, "0,0::G:0");
    parseLedStripConfig(1, "1,0::G:0");
    parseLedStripConfig(2, "2,0::G:0");
    parseLedStripConfig(3, "3,0::G:0");
#endif
#ifdef USE_GPS
    gpsConfigMutable()->provider = GPS_UBLOX;
    gpsConfigMutable()->gps_ublox_use_galileo = true;
#endif
#ifdef USE_VTX_RTC6705
    // Maximum power while armed, lowest power while disarmed.
    vtxSettingsConfigMutable()->power = VTX_RTC6705_POWER_COUNT - 1;
    vtxSettingsConfigMutable()->lowPowerDisarm = 1;
    // Factory band F, channel 4 (5800 MHz).
    vtxSettingsConfigMutable()->band = 4;
    vtxSettingsConfigMutable()->channel = 4;
    vtxSettingsConfigMutable()->freq = 5800;
#endif
#ifdef USE_GPS_RESCUE
    // Five satellites to arm and set home, for bench tests with a weak sky view.
    gpsRescueConfigMutable()->minSats = 5;
    failsafeConfigMutable()->failsafe_procedure = FAILSAFE_PROCEDURE_GPS_RESCUE;
#endif
#ifdef USE_RX_EXPRESSLRS
    // UID of the binding phrase "nerdCopter": first six bytes of the MD5 of -DMY_BINDING_PHRASE="nerdCopter".
    static const uint8_t bindingPhraseUid[6] = { 0x36, 0xA4, 0x7E, 0x30, 0x14, 0xD4 };
    memcpy(rxExpressLrsSpiConfigMutable()->UID, bindingPhraseUid, sizeof(bindingPhraseUid));
#endif
    // Test switch layout: aux index, permanent mode id, aux channel, start and end of the range.
    static const struct {
        uint8_t permanentId;
        uint8_t auxChannel;
        uint16_t start;
        uint16_t end;
    } modeDefaults[] = {
        { 0, 0, 1325, 2100 },
        { 1, 4, 1825, 2100 },
        { 13, 2, 1825, 2100 },
        { 26, 1, 1825, 2100 },
        { 35, 3, 1825, 2100 },
        { 36, 3, 1375, 2100 },
    };
    for (unsigned i = 0; i < ARRAYLEN(modeDefaults); i++) {
        const box_t *box = findBoxByPermanentId(modeDefaults[i].permanentId);
        if (!box) {
            continue;
        }
        modeActivationCondition_t *mac = modeActivationConditionsMutable(i);
        mac->modeId = box->boxId;
        mac->auxChannelIndex = modeDefaults[i].auxChannel;
        mac->range.startStep = CHANNEL_VALUE_TO_STEP(modeDefaults[i].start);
        mac->range.endStep = CHANNEL_VALUE_TO_STEP(modeDefaults[i].end);
    }
    // Not supported: the reference VTX table (5 bands, 8 channels). EF has no VTX table.
}
#endif
