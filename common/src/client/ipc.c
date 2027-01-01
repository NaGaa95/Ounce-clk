/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#define NX_SERVICE_ASSUME_NON_DOMAIN
#include <ounceclk/client/ipc.h>
#include <kaihen.h>

static Service g_ounceclkSrv;

static const HenPluginName g_ounceclkName = {OUNCECLK_PLUGIN_NAME};

static Result openHen(Service* out)
{
    // The loader's own session, don't close it
    Service ro;
    const Result rc = kaihenGetRoSession(&ro);
    return R_FAILED(rc) ? rc : kaihenOpenHomebrewSession(&ro, out);
}

Result ounceclkIpcInitialize(void)
{
    Service hen;
    Result rc = openHen(&hen);
    if(R_SUCCEEDED(rc))
    {
        rc = henOpenPlugin(&hen, &g_ounceclkName, &g_ounceclkSrv);
        serviceClose(&hen);
    }
    return rc;
}

Result ounceclkIpcRestartPlugin(void)
{
    Service hen;
    Result rc = openHen(&hen);
    if(R_SUCCEEDED(rc))
    {
        rc = henRunPluginAction(&hen, &g_ounceclkName, HenPluginAction_Restart);
        serviceClose(&hen);
    }
    return rc;
}

void ounceclkIpcExit(void)
{
    serviceClose(&g_ounceclkSrv);
}

Result ounceclkIpcGetVersion(OunceClkIpc_Version* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetVersion, *out);
}

Result ounceclkIpcGetStatus(OunceClkStatus* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetStatus, *out);
}

Result ounceclkIpcGetSensors(OunceClkSensors* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetSensors, *out);
}

Result ounceclkIpcGetProfiles(u64 tid, OunceClkTitleProfileList* out)
{
    return serviceDispatchInOut(&g_ounceclkSrv, OunceClkIpcCmd_GetProfiles, tid, *out);
}

Result ounceclkIpcSetProfiles(const OunceClkTitleProfileList* profiles)
{
    return serviceDispatchIn(&g_ounceclkSrv, OunceClkIpcCmd_SetProfiles, *profiles);
}

Result ounceclkIpcSetEnabled(bool enabled)
{
    const u32 in = enabled;
    return serviceDispatchIn(&g_ounceclkSrv, OunceClkIpcCmd_SetEnabled, in);
}

Result ounceclkIpcSetOverride(OunceClkModule module, u32 hz)
{
    const OunceClkIpc_SetOverride_Args args = {.module = module, .hz = hz};
    return serviceDispatchIn(&g_ounceclkSrv, OunceClkIpcCmd_SetOverride, args);
}

Result ounceclkIpcGetConfigValues(OunceClkConfigValueList* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetConfigValues, *out);
}

Result ounceclkIpcSetConfigValue(OunceClkConfigValue value, u32 input)
{
    const OunceClkIpc_SetConfigValue_Args args = {.value = value, .input = input};
    return serviceDispatchIn(&g_ounceclkSrv, OunceClkIpcCmd_SetConfigValue, args);
}

Result ounceclkIpcGetFreqList(OunceClkModule module, u32* list, u32 maxCount, u32* outCount)
{
    u32 total = 0;
    *outCount = 0;
    do
    {
        const OunceClkIpc_GetFreqList_Args args = {.module = module, .first = *outCount};
        OunceClkIpc_FreqList piece;
        const Result rc = serviceDispatchInOut(&g_ounceclkSrv, OunceClkIpcCmd_GetFreqList, args, piece);
        if(R_FAILED(rc))
        {
            return rc;
        }

        total = piece.total < maxCount ? piece.total : maxCount;
        for(u32 i = 0; i < OUNCECLK_IPC_FREQS_MAX && *outCount < total; i++)
        {
            list[(*outCount)++] = piece.hz[i];
        }
    } while(*outCount < total);
    return 0;
}

Result ounceclkIpcGetFanCurve(OunceClkFanCurve* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetFanCurve, *out);
}

Result ounceclkIpcSetFanCurve(const OunceClkFanCurve* curve)
{
    return serviceDispatchIn(&g_ounceclkSrv, OunceClkIpcCmd_SetFanCurve, *curve);
}

Result ounceclkIpcGetSpeedo(OunceClkSpeedo* out)
{
    return serviceDispatchOut(&g_ounceclkSrv, OunceClkIpcCmd_GetSpeedo, *out);
}
