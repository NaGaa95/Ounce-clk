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

typedef enum
{
    OunceClkProfile_Handheld = 0,
    OunceClkProfile_HandheldCharging,
    OunceClkProfile_HandheldChargingOfficial,
    OunceClkProfile_Docked,
    OunceClkProfile_EnumMax
} OunceClkProfile;

typedef enum
{
    OunceClkModule_CPU = 0,
    OunceClkModule_GPU,
    OunceClkModule_MEM,
    OunceClkModule_EnumMax
} OunceClkModule;

typedef enum
{
    OunceClkThermalSensor_SOC = 0,
    OunceClkThermalSensor_PCB,
    OunceClkThermalSensor_Skin,
    OunceClkThermalSensor_CPU,
    OunceClkThermalSensor_GPU,
    OunceClkThermalSensor_SOC0, // SOC0 and SOC1 are next to the CPU and the GPU
    OunceClkThermalSensor_SOC1,
    OunceClkThermalSensor_Battery,
    OunceClkThermalSensor_EnumMax
} OunceClkThermalSensor;

typedef enum
{
    OunceClkVoltage_CPU = 0,
    OunceClkVoltage_GPU,
    OunceClkVoltage_SOC,
    OunceClkVoltage_VDD2,
    OunceClkVoltage_VDDQ,
    OunceClkVoltage_EnumMax
} OunceClkVoltage;

typedef enum
{
    OunceClkPowerSensor_Now = 0,
    OunceClkPowerSensor_Avg,
    OunceClkPowerSensor_EnumMax
} OunceClkPowerSensor;

typedef enum
{
    OunceClkLimit_None = 0,
    OunceClkLimit_Heat,
    OunceClkLimit_Battery,
    OunceClkLimit_Charger,
    OunceClkLimit_BoostMode,
    OunceClkLimit_EnumMax
} OunceClkLimit;

typedef enum
{
    OunceClkFanProfile_None = 0, // Same as in the settings
    OunceClkFanProfile_Silence,
    OunceClkFanProfile_Default, // The console's own control
    OunceClkFanProfile_Performance,
    OunceClkFanProfile_Custom,
    OunceClkFanProfile_EnumMax
} OunceClkFanProfile;

#define OUNCECLK_ENUM_VALID(n, v) ((uint32_t)(v) < (uint32_t)n##_EnumMax)

// Games run on the first six
#define OUNCECLK_CORE_COUNT 8
#define OUNCECLK_GAME_CORE_COUNT 6

#define OUNCECLK_FREQ_LIST_MAX 32

#define OUNCECLK_BATTERY_MAX_GPU_MHZ 561U
#define OUNCECLK_BATTERY_MAX_MEM_MHZ 2133U

#define OUNCECLK_FAN_POINT_COUNT 8
#define OUNCECLK_FAN_FIRST_CELSIUS 40
#define OUNCECLK_FAN_STEP_CELSIUS 5

typedef struct
{
    uint8_t percent[OUNCECLK_FAN_POINT_COUNT]; // 0 is off until the next point
} OunceClkFanCurve;

#define OUNCECLK_HOME_MENU_TID 0x0400000000001000ULL

typedef struct
{
    uint32_t cpuSpeedo;
    uint32_t socSpeedo;
    uint32_t cpuIddq;
    uint32_t socIddq;
} OunceClkSpeedo;

static inline OunceClkFanCurve ounceclkGetFanPreset(OunceClkFanProfile profile)
{
    const OunceClkFanCurve silence = {{0, 20, 25, 30, 35, 45, 60, 80}};
    const OunceClkFanCurve performance = {{20, 30, 35, 45, 60, 75, 100, 100}};
    const OunceClkFanCurve custom = {{0, 20, 25, 35, 45, 60, 80, 100}};
    return profile == OunceClkFanProfile_Silence ? silence : (profile == OunceClkFanProfile_Performance ? performance : custom);
}

static inline OunceClkProfile ounceclkGetFallbackProfile(OunceClkProfile profile)
{
    switch(profile)
    {
        case OunceClkProfile_HandheldChargingOfficial:
            return OunceClkProfile_HandheldCharging;
        case OunceClkProfile_HandheldCharging:
            return OunceClkProfile_Handheld;
        default:
            return OunceClkProfile_EnumMax;
    }
}

static inline const char* ounceclkFormatModule(OunceClkModule module, bool pretty)
{
    switch(module)
    {
        case OunceClkModule_CPU:
            return pretty ? "CPU" : "cpu";
        case OunceClkModule_GPU:
            return pretty ? "GPU" : "gpu";
        case OunceClkModule_MEM:
            return pretty ? "Memory" : "mem";
        default:
            return NULL;
    }
}

static inline const char* ounceclkFormatThermalSensor(OunceClkThermalSensor thermSensor)
{
    switch(thermSensor)
    {
        case OunceClkThermalSensor_SOC:
            return "soc";
        case OunceClkThermalSensor_PCB:
            return "pcb";
        case OunceClkThermalSensor_Skin:
            return "skin";
        case OunceClkThermalSensor_CPU:
            return "cpu";
        case OunceClkThermalSensor_GPU:
            return "gpu";
        case OunceClkThermalSensor_SOC0:
            return "soc0";
        case OunceClkThermalSensor_SOC1:
            return "soc1";
        case OunceClkThermalSensor_Battery:
            return "battery";
        default:
            return NULL;
    }
}

static inline const char* ounceclkFormatVoltage(OunceClkVoltage voltage)
{
    switch(voltage)
    {
        case OunceClkVoltage_CPU:
            return "cpu";
        case OunceClkVoltage_GPU:
            return "gpu";
        case OunceClkVoltage_SOC:
            return "soc";
        case OunceClkVoltage_VDD2:
            return "vdd2";
        case OunceClkVoltage_VDDQ:
            return "vddq";
        default:
            return NULL;
    }
}

static inline const char* ounceclkFormatProfile(OunceClkProfile profile, bool pretty)
{
    switch(profile)
    {
        case OunceClkProfile_Docked:
            return pretty ? "Docked" : "docked";
        case OunceClkProfile_Handheld:
            return pretty ? "Handheld" : "handheld";
        case OunceClkProfile_HandheldCharging:
            return pretty ? "Charging" : "handheld_charging";
        case OunceClkProfile_HandheldChargingOfficial:
            return pretty ? "Official Charger" : "handheld_charging_official";
        default:
            return NULL;
    }
}

// Above it, the console halves the CPU and GPU speed on battery. 0 = no limit
static inline uint32_t ounceclkGetMaxMHz(OunceClkProfile profile, OunceClkModule module)
{
    if(profile != OunceClkProfile_Handheld)
    {
        return 0;
    }
    return module == OunceClkModule_GPU ? OUNCECLK_BATTERY_MAX_GPU_MHZ : (module == OunceClkModule_MEM ? OUNCECLK_BATTERY_MAX_MEM_MHZ : 0);
}

static inline const char* ounceclkFormatLimit(OunceClkLimit limit)
{
    switch(limit)
    {
        case OunceClkLimit_Heat:
            return "Too hot";
        case OunceClkLimit_Battery:
            return "Low battery";
        case OunceClkLimit_Charger:
            return "Needs charger";
        case OunceClkLimit_BoostMode:
            return "Boost mode";
        default:
            return "";
    }
}

static inline const char* ounceclkFormatFanProfile(OunceClkFanProfile profile)
{
    switch(profile)
    {
        case OunceClkFanProfile_Silence:
            return "Silence";
        case OunceClkFanProfile_Default:
            return "Default";
        case OunceClkFanProfile_Performance:
            return "Performance";
        case OunceClkFanProfile_Custom:
            return "Custom";
        default:
            return NULL;
    }
}
