/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

// kaiHEN limits messages to 64 bytes, so longer lists are read in pieces

#pragma once

#include <assert.h>
#include <stdint.h>
#include "board.h"
#include "config.h"

#define OUNCECLK_IPC_API_VERSION 5
#define OUNCECLK_PLUGIN_NAME "Ounce-clk"
#define OUNCECLK_IPC_MESSAGE_SIZE 64

enum OunceClkIpcCmd
{
    OunceClkIpcCmd_GetVersion = 0,
    OunceClkIpcCmd_GetStatus = 1,
    OunceClkIpcCmd_GetSensors = 2,
    OunceClkIpcCmd_GetProfiles = 3,
    OunceClkIpcCmd_SetProfiles = 4,
    OunceClkIpcCmd_SetEnabled = 5,
    OunceClkIpcCmd_SetOverride = 6,
    OunceClkIpcCmd_GetConfigValues = 7,
    OunceClkIpcCmd_SetConfigValue = 8,
    OunceClkIpcCmd_GetFreqList = 9,
    OunceClkIpcCmd_GetFanCurve = 10,
    OunceClkIpcCmd_SetFanCurve = 11,
    OunceClkIpcCmd_GetSpeedo = 12,
};

typedef struct
{
    uint32_t apiVersion;
    char version[28];
} OunceClkIpc_Version;

enum
{
    OunceClkStatusFlag_Enabled = 1 << 0,
    OunceClkStatusFlag_CpuSlowed = 1 << 1,
};

typedef struct
{
    uint64_t applicationId;
    uint32_t flags;
    uint8_t profile;
    uint8_t limit;
    uint32_t freqs[OunceClkModule_EnumMax];         // Hz
    uint32_t overrideFreqs[OunceClkModule_EnumMax]; // Hz, 0 for none
    uint32_t realCpuHz;                             // Hz, 0 if not measured
} OunceClkStatus;

#define OUNCECLK_SENSOR_UNKNOWN INT16_MIN
#define OUNCECLK_LOAD_UNKNOWN 0xFF
#define OUNCECLK_FAN_RPM_UNKNOWN 0xFFFF

typedef struct
{
    int16_t temps[OunceClkThermalSensor_EnumMax]; // Tenths of a degree
    uint16_t fanRpm;
    uint32_t voltages[OunceClkVoltage_EnumMax];   // uV
    int32_t power[OunceClkPowerSensor_EnumMax];   // mW, negative on battery
    uint8_t cpuLoad[OUNCECLK_CORE_COUNT];         // Percent
    uint8_t gpuLoad;
    uint8_t fan;
} OunceClkSensors;

typedef struct
{
    uint64_t tid;
    uint16_t mhzMap[OunceClkProfile_EnumMax][OunceClkModule_EnumMax];
    uint8_t fanProfiles[OunceClkProfile_EnumMax];
} OunceClkTitleProfileList;

typedef struct
{
    uint32_t module;
    uint32_t hz;
} OunceClkIpc_SetOverride_Args;

typedef struct
{
    uint32_t value;
    uint32_t input;
} OunceClkIpc_SetConfigValue_Args;

typedef struct
{
    uint32_t module;
    uint32_t first;
} OunceClkIpc_GetFreqList_Args;

#define OUNCECLK_IPC_FREQS_MAX 15

typedef struct
{
    uint32_t total;
    uint32_t hz[OUNCECLK_IPC_FREQS_MAX];
} OunceClkIpc_FreqList;

static_assert(sizeof(OunceClkIpc_Version) == 32, "OunceClkIpc_Version");
static_assert(sizeof(OunceClkStatus) <= OUNCECLK_IPC_MESSAGE_SIZE, "OunceClkStatus");
static_assert(sizeof(OunceClkSensors) <= OUNCECLK_IPC_MESSAGE_SIZE, "OunceClkSensors");
static_assert(sizeof(OunceClkTitleProfileList) == 40, "OunceClkTitleProfileList");
static_assert(sizeof(OunceClkConfigValueList) <= OUNCECLK_IPC_MESSAGE_SIZE, "OunceClkConfigValueList");
static_assert(sizeof(OunceClkIpc_FreqList) == OUNCECLK_IPC_MESSAGE_SIZE, "OunceClkIpc_FreqList");
