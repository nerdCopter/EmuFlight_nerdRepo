/*
 * This file is part of EmuFlight.
 *
 * EmuFlight is free software. You can redistribute this software
 * and/or modify this software under the terms of the GNU General
 * Public License as published by the Free Software Foundation,
 * either version 3 of the License, or (at your option) any later
 * version.
 *
 * EmuFlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty
 * of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdint.h>
#include <string.h>

extern "C" {
    #include "platform.h"

    #include "drivers/beesign.h"
    #include "drivers/vtx_common.h"

    #include "io/vtx.h"
    #include "io/vtx_beesign.h"
    #include "io/vtx_string.h"

    beeSignDevice_t bsDevice;

    static vtxDevice_t *captured;
    static int bandChannelSends;
    static int modeSends;

    vtxSettingsConfig_t vtxSettingsConfig_System;
    void vtxCommonSetDevice(vtxDevice_t *vtxDevice) { captured = vtxDevice; }
    bool checkBeesignSerialPort(void) { return true; }
    bool bsValidateBandAndChannel(uint8_t band, uint8_t channel) {
        return band >= BEESIGN_MIN_BAND && band <= BEESIGN_MAX_BAND &&
               channel >= BEESIGN_MIN_CHANNEL && channel <= BEESIGN_MAX_CHANNEL;
    }
    void bsSetBandAndChannel(uint8_t, uint8_t) { bandChannelSends++; }
    void bsSetVtxMode(uint8_t) { modeSends++; }
    void bsSetPower(uint8_t) {}
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

static_assert(BEESIGN_RESEND_MAX == 6, "resend limit changed: update the tests");

namespace {

constexpr uint8_t R8_DEVICE_CHANNEL = 39;
constexpr uint16_t R8_FREQ = 5917;

void deviceReports(uint8_t mode, uint8_t channel, uint16_t freq)
{
    bsDevice.version = 1;
    bsDevice.mode = mode;
    bsDevice.channel = channel;
    bsDevice.freq = freq;
}

bool getBand(uint8_t *band, uint8_t *channel)
{
    return captured->vTable->getBandAndChannel(captured, band, channel);
}

void setBand(uint8_t band, uint8_t channel)
{
    captured->vTable->setBandAndChannel(captured, band, channel);
}

class BeesignTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        memset(&bsDevice, 0, sizeof(bsDevice));
        memset(&vtxSettingsConfig_System, 0, sizeof(vtxSettingsConfig_System));
        captured = nullptr;
        beesignVtxInit();
        ASSERT_NE(captured, nullptr);
        // A tuned report clears the resend counter left by an earlier test.
        deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, R8_FREQ);
        uint8_t band, channel;
        getBand(&band, &channel);
        bandChannelSends = 0;
        modeSends = 0;
    }
};

} // namespace

TEST_F(BeesignTest, ReportsBandWhenFrequencyMatchesTable)
{
    uint8_t band = 0, channel = 0;
    ASSERT_TRUE(getBand(&band, &channel));
    EXPECT_EQ(5, band);
    EXPECT_EQ(8, channel);
}

TEST_F(BeesignTest, ReportsNoBandWhenChannelIndexHasInvalidFrequency)
{
    // Hardware status seen with no video: channel 39, frequency 0xFFFF.
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    uint8_t band = 9, channel = 0;
    ASSERT_TRUE(getBand(&band, &channel));
    EXPECT_EQ(0, band);
}

TEST_F(BeesignTest, ReportsNoBandWhenFrequencyIsAnotherChannel)
{
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 5880);
    uint8_t band = 9, channel = 0;
    ASSERT_TRUE(getBand(&band, &channel));
    EXPECT_EQ(0, band);
}

TEST_F(BeesignTest, ReportsNoBandOutsideRaceMode)
{
    deviceReports(BEESIGN_VTX_MODE_MANU, R8_DEVICE_CHANNEL, R8_FREQ);
    uint8_t band = 9, channel = 0;
    ASSERT_TRUE(getBand(&band, &channel));
    EXPECT_EQ(0, band);
}

TEST_F(BeesignTest, ResendsTheUserChannelUpToTheLimitThenStops)
{
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    for (int i = 0; i < BEESIGN_RESEND_MAX + 5; i++) {
        setBand(5, 8);
    }
    EXPECT_EQ(BEESIGN_RESEND_MAX, bandChannelSends);
}

TEST_F(BeesignTest, TunedReportRearmsTheResend)
{
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    for (int i = 0; i < BEESIGN_RESEND_MAX + 2; i++) {
        setBand(5, 8);
    }
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, R8_FREQ);
    uint8_t band, channel;
    getBand(&band, &channel);
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    bandChannelSends = 0;
    setBand(5, 8);
    EXPECT_EQ(1, bandChannelSends);
}

TEST_F(BeesignTest, ChangedChannelRearmsTheResend)
{
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    for (int i = 0; i < BEESIGN_RESEND_MAX + 2; i++) {
        setBand(5, 8);
    }
    bandChannelSends = 0;
    setBand(1, 8);
    EXPECT_EQ(1, bandChannelSends);
}

TEST_F(BeesignTest, SendsRaceModeBeforeChannelOutsideRaceMode)
{
    deviceReports(BEESIGN_VTX_MODE_MANU, 7, 5725);
    setBand(5, 8);
    EXPECT_EQ(1, modeSends);
    EXPECT_EQ(0, bandChannelSends);
}

TEST_F(BeesignTest, InvalidBandAndChannelSendNothing)
{
    deviceReports(BEESIGN_VTX_MODE_RACE, R8_DEVICE_CHANNEL, 0xFFFF);
    setBand(0, 8);
    setBand(6, 8);
    setBand(5, 0);
    setBand(5, 9);
    EXPECT_EQ(0, bandChannelSends);
    EXPECT_EQ(0, modeSends);
}
