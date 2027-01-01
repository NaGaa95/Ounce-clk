#define NX_SERVICE_ASSUME_NON_DOMAIN
#include "regulator.h"

namespace
{
    enum ManagerCmd : std::uint32_t
    {
        ManagerCmd_OpenSession = 0,
    };

    enum SessionCmd : std::uint32_t
    {
        SessionCmd_GetVoltageInMicroVolt = 4,
    };

    Service g_manager = {};
}

Result Regulator::InitializeService()
{
    return smGetService(&g_manager, "rgltr");
}

void Regulator::ExitService()
{
    serviceClose(&g_manager);
}

Result Regulator::Open(std::uint32_t deviceCode)
{
    const Result rc = serviceDispatchIn(&g_manager, ManagerCmd_OpenSession, deviceCode,
        .out_num_objects = 1,
        .out_objects = &this->session,
    );
    this->isOpen = R_SUCCEEDED(rc);
    return rc;
}

void Regulator::Close()
{
    if(this->isOpen)
    {
        this->isOpen = false;
        serviceClose(&this->session);
    }
}

std::uint32_t Regulator::GetVoltage()
{
    std::uint32_t uv = 0;
    return this->isOpen && R_SUCCEEDED(serviceDispatchOut(&this->session, SessionCmd_GetVoltageInMicroVolt, uv)) ? uv : 0;
}
