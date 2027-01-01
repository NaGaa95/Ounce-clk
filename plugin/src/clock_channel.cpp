#include "clock_channel.h"

#include <iterator>
#include "log.h"

namespace
{
    constexpr PcvModuleId ModuleIds[OunceClkModule_EnumMax] = {PcvModuleId_CpuBus, PcvModuleId_GPU, PcvModuleId_EMC};
    constexpr std::uint32_t OpenSessionParameter = 3;
    // The CPU voltage can lag behind the clock, setting it again fixes that
    constexpr std::uint64_t CpuSettleNs = 300000ULL;
    constexpr int MaxInexactCount = 4;
}

Result ClockChannel::Open()
{
    Result rc = clkrstOpenSession(&this->session, ModuleIds[this->module], OpenSessionParameter);
    if(R_FAILED(rc))
    {
        return rc;
    }

    // Only the lowest and the highest one
    u32 range[2] = {};
    PcvClockRatesListType type = PcvClockRatesListType_Invalid;
    s32 count = 0;
    rc = clkrstGetPossibleClockRates(&this->session, range, std::size(range), &type, &count);
    if(R_SUCCEEDED(rc) && type == PcvClockRatesListType_Range && count == std::size(range))
    {
        this->freqs.Fill(this->module, range[0], range[1]);
    }

    if(!this->freqs.count)
    {
        clkrstCloseSession(&this->session);
        return R_FAILED(rc) ? rc : MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }

    this->isOpen = true;
    this->systemHz = this->GetHz();
    Log::Line(
        "[clk] %s: %u to %u MHz, now %u MHz",
        ounceclkFormatModule(this->module, true),
        this->freqs.list[0] / 1000000,
        this->freqs.GetHighestHz() / 1000000,
        this->systemHz / 1000000
    );
    return 0;
}

void ClockChannel::Close()
{
    if(this->isOpen)
    {
        this->isOpen = false;
        clkrstCloseSession(&this->session);
    }
}

std::uint32_t ClockChannel::GetHz()
{
    u32 hz = 0;
    return this->isOpen && R_SUCCEEDED(clkrstGetClockRate(&this->session, &hz)) ? hz : 0;
}

bool ClockChannel::Set(std::uint32_t hz)
{
    Result rc = clkrstSetClockRate(&this->session, hz);
    if(R_SUCCEEDED(rc) && this->module == OunceClkModule_CPU)
    {
        const std::uint32_t newHz = this->GetHz();
        svcSleepThread(CpuSettleNs);
        if(this->GetHz() == newHz)
        {
            rc = clkrstSetClockRate(&this->session, hz);
        }
    }

    if(R_FAILED(rc) && this->failedHz != hz)
    {
        this->failedHz = hz;
        Log::Line(
            "[clk] %s: can't set %u MHz: [0x%x] %04d-%04d",
            ounceclkFormatModule(this->module, true),
            hz / 1000000,
            rc,
            R_MODULE(rc),
            R_DESCRIPTION(rc)
        );
    }
    return R_SUCCEEDED(rc);
}

void ClockChannel::Hold(std::uint32_t hz)
{
    const std::uint32_t currentHz = this->GetHz();
    const bool isKnown = this->isHeld && this->requestedHz == hz && currentHz == this->appliedHz;
    if(!currentHz || (isKnown && (currentHz == hz || this->inexactCount >= MaxInexactCount)))
    {
        return;
    }

    if(!this->isHeld || currentHz != this->appliedHz)
    {
        this->systemHz = currentHz;
    }

    // Can fail with the clock already changed
    const bool wasHeld = this->isHeld;
    this->isHeld = true;
    if(!this->Set(hz))
    {
        this->isHeld = wasHeld || this->GetHz() != currentHz;
        this->requestedHz = this->isHeld ? hz : 0;
        this->appliedHz = this->GetHz();
        return;
    }

    this->failedHz = 0;
    const std::uint32_t newHz = this->GetHz();
    if(newHz == hz)
    {
        this->inexactCount = 0;
    }
    else
    {
        this->inexactCount = isKnown && newHz == this->appliedHz ? this->inexactCount + 1 : 1;
        if(this->inexactCount == MaxInexactCount)
        {
            Log::Line("[clk] %s: runs at %u kHz instead of %u", ounceclkFormatModule(this->module, true), newHz / 1000, hz / 1000);
        }
    }
    this->requestedHz = hz;
    this->appliedHz = newHz;
}

void ClockChannel::Release(std::uint32_t stockHz)
{
    if(!this->isHeld)
    {
        return;
    }

    const std::uint32_t currentHz = this->GetHz();
    if(currentHz && this->appliedHz && currentHz != this->appliedHz)
    {
        this->isHeld = false;
        return;
    }

    const std::uint32_t hz = stockHz ? stockHz : this->systemHz;
    if(hz && this->Set(hz))
    {
        this->isHeld = false;
    }
}

bool ClockChannel::HasLost(std::uint32_t currentHz)
{
    if(!this->isHeld || !currentHz || currentHz == this->appliedHz)
    {
        return false;
    }

    this->systemHz = currentHz;
    return true;
}

std::uint32_t ClockChannel::GetSystemHz()
{
    return this->isHeld ? this->systemHz : this->GetHz();
}
