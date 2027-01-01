/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "ipc_service.h"

#include <cstdio>
#include <cstring>

namespace
{
    constexpr Result BadInput = MAKERESULT(Module_Libnx, LibnxError_BadInput);

    // Can be padded
    template<typename T>
    bool ReadInput(const void* in, std::size_t inSize, T* out)
    {
        static_assert(sizeof(T) <= OUNCECLK_IPC_MESSAGE_SIZE);
        if(inSize < sizeof(T))
        {
            return false;
        }
        std::memcpy(out, in, sizeof(T));
        return true;
    }

    template<typename T>
    Result WriteOutput(const T& value, void* out, std::size_t* outSize)
    {
        static_assert(sizeof(T) <= OUNCECLK_IPC_MESSAGE_SIZE);
        std::memcpy(out, &value, sizeof(T));
        *outSize = sizeof(T);
        return 0;
    }
}

static_assert(OUNCECLK_IPC_MESSAGE_SIZE == KAIHEN_PLUGIN_MESSAGE_SIZE);

Result IpcService::Start(::Handle controlSession)
{
    Result rc = eventCreate(&this->wakeEvent, true);
    if(R_FAILED(rc))
    {
        return rc;
    }

    rc = pluginServiceStart(&this->service, controlSession, &IpcService::HandleCommand, this);
    if(R_SUCCEEDED(rc))
    {
        rc = pluginServiceAcceptExit(&this->service, &this->exitEvent);
        if(R_SUCCEEDED(rc))
        {
            return 0;
        }
        pluginServiceStop(&this->service);
    }

    eventClose(&this->wakeEvent);
    return rc;
}

void IpcService::Stop()
{
    pluginServiceStop(&this->service);
    eventClose(&this->wakeEvent);
}

Result IpcService::HandleCommand(u32 cmd, const void* in, size_t inSize, void* out, size_t* outSize, void* context)
{
    *outSize = 0;
    return static_cast<IpcService*>(context)->Dispatch(cmd, in, inSize, out, outSize);
}

Result IpcService::Dispatch(u32 cmd, const void* in, size_t inSize, void* out, size_t* outSize)
{
    switch(cmd)
    {
        case OunceClkIpcCmd_GetVersion:
        {
            OunceClkIpc_Version version = {};
            version.apiVersion = OUNCECLK_IPC_API_VERSION;
            std::snprintf(version.version, sizeof(version.version), "%s", TARGET_VERSION);
            return WriteOutput(version, out, outSize);
        }
        case OunceClkIpcCmd_GetStatus:
        {
            OunceClkStatus status;
            if(this->clockManager->GetStatus(&status))
            {
                eventFire(&this->wakeEvent);
            }
            return WriteOutput(status, out, outSize);
        }
        case OunceClkIpcCmd_GetSensors:
        {
            OunceClkSensors sensors;
            if(this->clockManager->GetSensors(&sensors))
            {
                eventFire(&this->wakeEvent);
            }
            return WriteOutput(sensors, out, outSize);
        }
        case OunceClkIpcCmd_GetProfiles:
        {
            u64 tid = 0;
            if(!ReadInput(in, inSize, &tid) || !tid)
            {
                return BadInput;
            }
            OunceClkTitleProfileList profiles;
            this->clockManager->GetProfiles(tid, &profiles);
            return WriteOutput(profiles, out, outSize);
        }
        case OunceClkIpcCmd_SetProfiles:
        {
            OunceClkTitleProfileList profiles;
            if(!ReadInput(in, inSize, &profiles) || !this->config->SetProfiles(profiles))
            {
                return BadInput;
            }
            break;
        }
        case OunceClkIpcCmd_SetEnabled:
        {
            u32 isEnabled = 0;
            if(!ReadInput(in, inSize, &isEnabled))
            {
                return BadInput;
            }
            this->config->SetEnabled(isEnabled != 0);
            break;
        }
        case OunceClkIpcCmd_SetOverride:
        {
            OunceClkIpc_SetOverride_Args args;
            if(!ReadInput(in, inSize, &args) || !OUNCECLK_ENUM_VALID(OunceClkModule, args.module))
            {
                return BadInput;
            }
            this->config->SetOverrideHz(static_cast<OunceClkModule>(args.module), args.hz);
            break;
        }
        case OunceClkIpcCmd_GetConfigValues:
        {
            OunceClkConfigValueList values;
            this->config->GetValues(&values);
            return WriteOutput(values, out, outSize);
        }
        case OunceClkIpcCmd_SetConfigValue:
        {
            OunceClkIpc_SetConfigValue_Args args;
            if(!ReadInput(in, inSize, &args) || !OUNCECLK_ENUM_VALID(OunceClkConfigValue, args.value) ||
               !this->config->SetValue(static_cast<OunceClkConfigValue>(args.value), args.input))
            {
                return BadInput;
            }
            break;
        }
        case OunceClkIpcCmd_GetFreqList:
        {
            OunceClkIpc_GetFreqList_Args args;
            if(!ReadInput(in, inSize, &args) || !OUNCECLK_ENUM_VALID(OunceClkModule, args.module))
            {
                return BadInput;
            }
            OunceClkIpc_FreqList list = {};
            list.total = this->clockManager->GetFreqs(static_cast<OunceClkModule>(args.module), args.first, list.hz, OUNCECLK_IPC_FREQS_MAX);
            return WriteOutput(list, out, outSize);
        }
        case OunceClkIpcCmd_GetFanCurve:
        {
            return WriteOutput(this->config->GetFanCurve(), out, outSize);
        }
        case OunceClkIpcCmd_SetFanCurve:
        {
            OunceClkFanCurve curve;
            if(!ReadInput(in, inSize, &curve) || !this->config->SetFanCurve(curve))
            {
                return BadInput;
            }
            break;
        }
        case OunceClkIpcCmd_GetSpeedo:
        {
            return WriteOutput(this->config->GetSpeedo(), out, outSize);
        }
        default:
            return KAIHEN_RESULT_UNKNOWN_COMMAND;
    }

    eventFire(&this->wakeEvent);
    return 0;
}
