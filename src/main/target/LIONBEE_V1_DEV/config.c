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

#include "common/axis.h"
#include "common/maths.h"
#include "common/utils.h"

#include "drivers/pwm_output.h"

#include "fc/controlrate_profile.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"

#include "flight/mixer.h"
#include "flight/pid.h"

#include "io/beeper.h"
#include "io/osd.h"

#include "pg/beeper.h"

#include "io/gps.h"
#include "io/ledstrip.h"
#include "io/serial.h"
#include "io/vtx.h"

#include "pg/rx_spi_expresslrs.h"

#include "drivers/vtx_rtc6705.h"

#include "config_helper.h"

static targetSerialPortFunction_t targetSerialPortFunction[] = {
    { SERIAL_PORT_UART5, FUNCTION_GPS },
};

// Personal test defaults, applied after the factory values on a config reset.
static void personalConfiguration(void)
{
    motorConfigMutable()->minthrottle = 1070;
    motorConfigMutable()->digitalIdleOffsetValue = 700;
    motorConfigMutable()->dev.useUnsyncedPwm = false;
    motorConfigMutable()->dev.motorPwmProtocol = PWM_TYPE_DSHOT300;
    motorConfigMutable()->dev.motorPwmRate = 480;
    motorConfigMutable()->motorPoleCount = 12;
    mixerConfigMutable()->yaw_motors_reversed = true;
    armingConfigMutable()->prearm_allow_rearm = true;
    pidConfigMutable()->pid_process_denom = 2;

    // Enable the RX_LOST and RX_SET dshot beacons; tone 3.
    beeperConfigMutable()->dshotBeaconTone = 3;
    beeperConfigMutable()->dshotBeaconOffFlags &= ~(BEEPER_GET_FLAG(BEEPER_RX_LOST) | BEEPER_GET_FLAG(BEEPER_RX_SET));

    // ARM, ANGLE, BEEPER, BLACKBOX, FLIP OVER AFTER CRASH, PREARM.
    static const struct {
        boxId_e mode;
        uint8_t channel;
        uint16_t start;
    } aux[] = {
        { BOXARM, 0, 1325 },
        { BOXANGLE, 4, 1825 },
        { BOXBEEPERON, 2, 1825 },
        { BOXBLACKBOX, 1, 1825 },
        { BOXFLIPOVERAFTERCRASH, 3, 1825 },
        { BOXPREARM, 3, 1375 },
    };
    for (unsigned i = 0; i < ARRAYLEN(aux); i++) {
        modeActivationCondition_t *mac = modeActivationConditionsMutable(i);
        mac->modeId = aux[i].mode;
        mac->auxChannelIndex = aux[i].channel;
        mac->range.startStep = CHANNEL_VALUE_TO_STEP(aux[i].start);
        mac->range.endStep = CHANNEL_VALUE_TO_STEP(2100);
        mac->modeLogic = MODELOGIC_OR;
        mac->linkedTo = 0;
    }

#ifdef USE_VTX_COMMON
    vtxSettingsConfigMutable()->band = 1;
    vtxSettingsConfigMutable()->channel = 8;
#endif

#ifdef USE_OSD
    osdConfig_t *osd = osdConfigMutable();
    osd->enabledWarnings |= (1 << OSD_WARNING_ARMING_DISABLE) | (1 << OSD_WARNING_BATTERY_NOT_FULL)
        | (1 << OSD_WARNING_BATTERY_WARNING) | (1 << OSD_WARNING_BATTERY_CRITICAL)
        | (1 << OSD_WARNING_VISUAL_BEEPER) | (1 << OSD_WARNING_CRASH_FLIP)
        | (1 << OSD_WARNING_ESC_FAIL) | (1 << OSD_WARNING_RC_SMOOTHING);
    osd->enabledWarnings &= ~((1 << OSD_WARNING_CORE_TEMPERATURE) | (1 << OSD_WARNING_DJI));
    osd->enabled_stats |= (1 << OSD_STAT_TIMER_1) | (1 << OSD_STAT_END_BATTERY);
    osd->rssi_alarm = 45;
    osd->logo_on_arming = 1; // always show the logo
    osd->timers[OSD_TIMER_1] = 2562;
    osd->item_pos[OSD_MAIN_BATT_VOLTAGE] = 2566;
    osd->item_pos[OSD_RSSI_VALUE] = 2552;
    osd->item_pos[OSD_CRSF_SNR] = 66;
    osd->item_pos[OSD_CRSF_RSSI] = 98;
    osd->item_pos[OSD_ITEM_TIMER_1] = 3591;
    osd->item_pos[OSD_ITEM_TIMER_2] = 1063;
    osd->item_pos[OSD_REMAINING_TIME_ESTIMATE] = 386;
    osd->item_pos[OSD_FLYMODE] = 3559;
    osd->item_pos[OSD_THROTTLE_POS] = 2583;
    osd->item_pos[OSD_VTX_CHANNEL] = 2086;
    osd->item_pos[OSD_CROSSHAIRS] = 0;
    osd->item_pos[OSD_CURRENT_DRAW] = 341;
    osd->item_pos[OSD_MAH_DRAWN] = 386;
    osd->item_pos[OSD_COMPASS_BAR] = 74;
    osd->item_pos[OSD_ROLL_PIDS] = 301;
    osd->item_pos[OSD_PITCH_PIDS] = 333;
    osd->item_pos[OSD_YAW_PIDS] = 365;
    osd->item_pos[OSD_POWER] = 88;
    osd->item_pos[OSD_PIDRATE_PROFILE] = 2054;
    osd->item_pos[OSD_WARNINGS] = 2419;
    osd->item_pos[OSD_AVG_CELL_VOLTAGE] = 2534;
    osd->item_pos[OSD_MAIN_BATT_USAGE] = 384;
    osd->item_pos[OSD_ESC_TMP] = 103;
    osd->item_pos[OSD_CORE_TEMPERATURE] = 3079;
#endif

    pidProfile_t *pid = pidProfilesMutable(0);
    pid->itermWindupPointPercent = 50;
    pid->i_decay = 2;
    pid->errorBoost = 0;
    pid->errorBoostYaw = 0;
    pid->errorBoostLimit = 0;
    pid->errorBoostLimitYaw = 0;
    pid->emuGravityGain = 70;
    pid->axis_lock_hz = 5;
    pid->directFF_yaw = 0;

    controlRateConfig_t *rates = controlRateProfilesMutable(0);
    rates->thrMid8 = 10;
    rates->thrExpo8 = 30;
    rates->rcRates[FD_YAW] = 90;
    rates->rcExpo[FD_ROLL] = 20;
    rates->rcExpo[FD_PITCH] = 20;
    rates->rcExpo[FD_YAW] = 20;
    rates->rates[FD_ROLL] = 75;
    rates->rates[FD_PITCH] = 75;
    rates->rates[FD_YAW] = 75;
}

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
#ifdef USE_RX_EXPRESSLRS
    // Local test build: UID of the binding phrase "nerdCopter".
    static const uint8_t uid[] = { 0x36, 0xa4, 0x7e, 0x30, 0x14, 0xd4 };
    memcpy(rxExpressLrsSpiConfigMutable()->UID, uid, sizeof(uid));
#endif
    personalConfiguration();
    // Not supported: the reference VTX table (5 bands, 8 channels). EF has no VTX table.
}
#endif
