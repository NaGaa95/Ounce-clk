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

#ifdef __cplusplus
extern "C" {
#endif

#include <switch.h>
#include "../board.h"
#include "../config.h"
#include "../ipc.h"

Result ounceclkIpcInitialize(void);
Result ounceclkIpcRestartPlugin(void);
void ounceclkIpcExit(void);

Result ounceclkIpcGetVersion(OunceClkIpc_Version* out);
Result ounceclkIpcGetStatus(OunceClkStatus* out);
Result ounceclkIpcGetSensors(OunceClkSensors* out);
Result ounceclkIpcGetProfiles(u64 tid, OunceClkTitleProfileList* out);
Result ounceclkIpcSetProfiles(const OunceClkTitleProfileList* profiles);
Result ounceclkIpcSetEnabled(bool enabled);
Result ounceclkIpcSetOverride(OunceClkModule module, u32 hz);
Result ounceclkIpcGetConfigValues(OunceClkConfigValueList* out);
Result ounceclkIpcSetConfigValue(OunceClkConfigValue value, u32 input);
Result ounceclkIpcGetFreqList(OunceClkModule module, u32* list, u32 maxCount, u32* outCount);
Result ounceclkIpcGetFanCurve(OunceClkFanCurve* out);
Result ounceclkIpcSetFanCurve(const OunceClkFanCurve* curve);
Result ounceclkIpcGetSpeedo(OunceClkSpeedo* out);

#ifdef __cplusplus
}
#endif
