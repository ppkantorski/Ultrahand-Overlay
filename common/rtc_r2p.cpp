/*
 * Copyright (c) 2020-2023 Studious Pancake
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "rtc_r2p.hpp"
#include "payload.hpp"

//#include <cstdio>

namespace Max77620Rtc {

    #define RTC_REBOOT_REASON_MAGIC 0x77 // 7-bit reg.

    #define MAX77620_RTC_I2C_ADDR       0x68

    #define MAX77620_RTC_NR_TIME_REGS   7

    #define MAX77620_RTC_RTCINT_REG     0x00
    #define MAX77620_RTC_RTCINTM_REG    0x01
    #define MAX77620_RTC_CONTROLM_REG   0x02
    #define MAX77620_RTC_CONTROL_REG    0x03
    #define  MAX77620_RTC_BIN_FORMAT    BIT(0)
    #define  MAX77620_RTC_24H           BIT(1)

    #define MAX77620_RTC_UPDATE0_REG    0x04
    #define  MAX77620_RTC_WRITE_UPDATE  BIT(0)
    #define  MAX77620_RTC_READ_UPDATE   BIT(4)

    #define MAX77620_RTC_UPDATE1_REG    0x05
    #define MAX77620_RTC_RTCSMPL_REG    0x06

    #define MAX77620_RTC_SEC_REG        0x07
    #define MAX77620_RTC_MIN_REG        0x08
    #define MAX77620_RTC_HOUR_REG       0x09
    #define  MAX77620_RTC_HOUR_PM_MASK  BIT(6)
    #define MAX77620_RTC_WEEKDAY_REG    0x0A
    #define MAX77620_RTC_MONTH_REG      0x0B
    #define MAX77620_RTC_YEAR_REG       0x0C
    #define MAX77620_RTC_DATE_REG       0x0D

    #define MAX77620_ALARM1_SEC_REG     0x0E
    #define MAX77620_ALARM1_MIN_REG     0x0F
    #define MAX77620_ALARM1_HOUR_REG    0x10
    #define MAX77620_ALARM1_WEEKDAY_REG 0x11
    #define MAX77620_ALARM1_MONTH_REG   0x12
    #define MAX77620_ALARM1_YEAR_REG    0x13
    #define MAX77620_ALARM1_DATE_REG    0x14
    #define MAX77620_ALARM2_SEC_REG     0x15
    #define MAX77620_ALARM2_MIN_REG     0x16
    #define MAX77620_ALARM2_HOUR_REG    0x17
    #define MAX77620_ALARM2_WEEKDAY_REG 0x18
    #define MAX77620_ALARM2_MONTH_REG   0x19
    #define MAX77620_ALARM2_YEAR_REG    0x1A
    #define MAX77620_ALARM2_DATE_REG    0x1B
    #define  MAX77620_RTC_ALARM_EN_MASK    BIT(7)

    namespace {

        bool i2c_send_byte(I2cSession &session, u8 reg, u8 val) {
            struct {
                u8 reg;
                u8 val;
            } __attribute__((packed)) cmd;
            static_assert(sizeof(cmd) == 2, "I2C command definition!");

            cmd.reg = reg;
            cmd.val = val;
            Result rc = i2csessionSendAuto(&session, &cmd, sizeof(cmd), I2cTransactionOption_All);

            if (R_FAILED(rc)) {
                return false;
            }

            return true;
        }

        bool i2c_recv_byte(I2cSession &session, u8 reg, u8 *out) {
            Result rc = 0;
            struct { u8 reg; } __attribute__((packed)) cmd;
            struct { u8 val; } __attribute__((packed)) rec;
            static_assert(sizeof(cmd) == 1, "I2C command definition!");
            static_assert(sizeof(rec) == 1, "I2C command definition!");

            cmd.reg = reg;
            if (R_FAILED(rc = i2csessionSendAuto(&session, &cmd, sizeof(cmd), I2cTransactionOption_All))) {
                return false;
            }

            if (R_FAILED(rc = i2csessionReceiveAuto(&session, &rec, sizeof(rec), I2cTransactionOption_All))) {
                return false;
            }

            *out = rec.val;

            return true;
        }

        bool max77620_rtc_stop_alarm(I2cSession &session) {
            u8 val = 0;

            // Update RTC regs from RTC clock.
            if (!i2c_send_byte(session, MAX77620_RTC_UPDATE0_REG, MAX77620_RTC_READ_UPDATE)) {
                return false;
            }
            svcSleepThread(16'000'000ul);

            // Stop alarm for both ALARM1 and ALARM2. Horizon uses ALARM2.
            for (int i = 0; i < (MAX77620_RTC_NR_TIME_REGS * 2); i++)
            {
                if (!i2c_recv_byte(session, MAX77620_ALARM1_SEC_REG + i, &val)) {
                    return false;
                }
                val &= ~MAX77620_RTC_ALARM_EN_MASK;
                if (!i2c_send_byte(session, MAX77620_ALARM1_SEC_REG + i, val)) {
                    return false;
                }
            }

            // Update RTC clock from RTC regs.
            auto const ret = i2c_send_byte(session, MAX77620_RTC_UPDATE0_REG, MAX77620_RTC_WRITE_UPDATE);

            svcSleepThread(16'000'000ul);

            return ret;
        }

        // Writes the reboot reason into both alarms, with its magic (as hekate's setter does)
        bool set_reboot_reason(I2cSession &session, rtc_reboot_reason_t const* rr) {
            bool const ret =
                max77620_rtc_stop_alarm(session) &&

                // Set reboot reason.
                i2c_send_byte(session, MAX77620_ALARM1_YEAR_REG, rr->enc.val1) &&
                i2c_send_byte(session, MAX77620_ALARM2_YEAR_REG, rr->enc.val2) &&

                // Set reboot reason magic.
                i2c_send_byte(session, MAX77620_ALARM1_WEEKDAY_REG, RTC_REBOOT_REASON_MAGIC) &&
                i2c_send_byte(session, MAX77620_ALARM2_WEEKDAY_REG, RTC_REBOOT_REASON_MAGIC) &&

                // Update RTC clock from RTC regs.
                i2c_send_byte(session, MAX77620_RTC_UPDATE0_REG, MAX77620_RTC_WRITE_UPDATE);

            svcSleepThread(16'000'000ul);
            return ret;
        }

        // Reads the reboot reason back from the RTC, as hekate will after the reboot: both magics
        // and both halves. Horizon uses ALARM2 too, so it can change between our writes.
        bool reboot_reason_set(I2cSession &session, rtc_reboot_reason_t const* rr) {
            u8 val1 = 0, val2 = 0, magic1 = 0, magic2 = 0;

            // Update RTC regs from RTC clock.
            if (!i2c_send_byte(session, MAX77620_RTC_UPDATE0_REG, MAX77620_RTC_READ_UPDATE)) {
                return false;
            }
            svcSleepThread(16'000'000ul);

            return i2c_recv_byte(session, MAX77620_ALARM1_YEAR_REG, &val1) &&
                   i2c_recv_byte(session, MAX77620_ALARM2_YEAR_REG, &val2) &&
                   i2c_recv_byte(session, MAX77620_ALARM1_WEEKDAY_REG, &magic1) &&
                   i2c_recv_byte(session, MAX77620_ALARM2_WEEKDAY_REG, &magic2) &&
                   magic1 == RTC_REBOOT_REASON_MAGIC && magic2 == RTC_REBOOT_REASON_MAGIC &&
                   val1 == rr->enc.val1 && val2 == rr->enc.val2;
        }

    }

    bool Reboot(rtc_reboot_reason_t const* rr) {
        I2cSession session = {};
        if (R_FAILED(i2cOpenSession(&session, I2cDevice_Max77620Rtc))) {
            i2cExit();
            return false;
        }

        // Written until it reads back right (a failed I2C transfer or a Horizon alarm write in
        // between), at most 3 times. Without it hekate would boot its default entry.
        bool ret = false;
        for (int attempt = 0; attempt < 3 && !ret; ++attempt) {
            ret = set_reboot_reason(session, rr) && reboot_reason_set(session, rr);
        }

        i2csessionClose(&session);

        // The reboot itself is requested by the caller, once its SD card is unmounted
        return ret;
    }
}