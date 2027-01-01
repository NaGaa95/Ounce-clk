/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "board.h"

typedef enum {
    OunceClkConfigValue_PollingIntervalMs = 0,
    OunceClkConfigValue_CpuBoostModeMHz,
    OunceClkConfigValue_AutoCpuBoost,
    OunceClkConfigValue_ThermalLimit,
    OunceClkConfigValue_CpuGovernor,
    OunceClkConfigValue_CpuGovernorMinMHz,
    OunceClkConfigValue_GpuGovernor,
    OunceClkConfigValue_GpuGovernorMinMHz,
    OunceClkConfigValue_FanProfile,
    OunceClkConfigValue_CsvWriteIntervalMs,
    OunceClkConfigValue_EnumMax,
} OunceClkConfigValue;

typedef struct {
    uint32_t values[OunceClkConfigValue_EnumMax];
} OunceClkConfigValueList;

static inline const char* ounceclkFormatConfigValue(OunceClkConfigValue val, bool pretty)
{
    switch(val)
    {
        case OunceClkConfigValue_PollingIntervalMs:
            return pretty ? "Polling Interval (ms)" : "poll_interval_ms";
        case OunceClkConfigValue_CpuBoostModeMHz:
            return pretty ? "CPU Boost Mode" : "cpu_boost_mode_mhz";
        case OunceClkConfigValue_AutoCpuBoost:
            return pretty ? "Auto CPU Boost" : "auto_cpu_boost";
        case OunceClkConfigValue_ThermalLimit:
            return pretty ? "Thermal Limit" : "thermal_limit_c";
        case OunceClkConfigValue_CpuGovernor:
            return pretty ? "CPU Governor" : "cpu_governor";
        case OunceClkConfigValue_CpuGovernorMinMHz:
            return pretty ? "CPU Minimum" : "cpu_governor_min_mhz";
        case OunceClkConfigValue_GpuGovernor:
            return pretty ? "GPU Governor" : "gpu_governor";
        case OunceClkConfigValue_GpuGovernorMinMHz:
            return pretty ? "GPU Minimum" : "gpu_governor_min_mhz";
        case OunceClkConfigValue_FanProfile:
            return pretty ? "Fan Profile" : "fan_profile";
        case OunceClkConfigValue_CsvWriteIntervalMs:
            return pretty ? "CSV write interval (ms)" : "csv_write_interval_ms";
        default:
            return NULL;
    }
}

static inline uint32_t ounceclkDefaultConfigValue(OunceClkConfigValue val)
{
    switch(val)
    {
        case OunceClkConfigValue_PollingIntervalMs:
            return 300;
        case OunceClkConfigValue_CpuBoostModeMHz:
            return 1523;
        case OunceClkConfigValue_ThermalLimit:
            return 75;
        case OunceClkConfigValue_CpuGovernorMinMHz:
            return 614;
        case OunceClkConfigValue_GpuGovernorMinMHz:
            return 306;
        case OunceClkConfigValue_FanProfile:
            return OunceClkFanProfile_Default;
        default:
            return 0;
    }
}

static inline bool ounceclkValidConfigValue(OunceClkConfigValue val, uint32_t input)
{
    switch(val)
    {
        case OunceClkConfigValue_PollingIntervalMs:
            return input >= 50 && input <= 5000;
        case OunceClkConfigValue_CpuBoostModeMHz:
            return input >= 1523 && input <= 1702;
        case OunceClkConfigValue_AutoCpuBoost:
        case OunceClkConfigValue_CpuGovernor:
        case OunceClkConfigValue_GpuGovernor:
            return input <= 1;
        case OunceClkConfigValue_ThermalLimit:
            return input == 0 || (input >= 60 && input <= 90);
        case OunceClkConfigValue_CpuGovernorMinMHz:
            return input >= 409 && input <= 1702;
        case OunceClkConfigValue_GpuGovernorMinMHz:
            return input >= 306 && input <= 1389;
        case OunceClkConfigValue_FanProfile:
            return input != OunceClkFanProfile_None && input < OunceClkFanProfile_EnumMax;
        case OunceClkConfigValue_CsvWriteIntervalMs:
            return input == 0 || (input >= 100 && input <= 3600000);
        default:
            return false;
    }
}
