#include "policy.h"

#include <algorithm>

namespace
{
    constexpr Policy::PerformanceConfiguration Configurations[] = {
        //  ID          docked boost  CPU boost    CPU          GPU          Memory
        {0x00030000U, false, false, false, {1100800000U,  561000000U, 2133000000U}},
        {0x00030001U, true,  false, false, { 998400000U, 1007250000U, 3200000000U}},
        {0x00030002U, false, true,  true,  {1523200000U,  306000000U, 2133000000U}},
        {0x00030003U, true,  true,  true,  {1523200000U,  306000000U, 3200000000U}},
        {0x00030004U, false, true,  false, {1100800000U,  306000000U, 2133000000U}},
        {0x00030005U, true,  true,  false, { 998400000U,  306000000U, 3200000000U}},
    };

    constexpr std::int32_t HeatMargin = 100; // Tenths of a degree
    constexpr std::uint64_t SlowPercent = 70;
}

const Policy::PerformanceConfiguration* Policy::FindConfiguration(std::uint32_t id)
{
    for(const PerformanceConfiguration& configuration : Configurations)
    {
        if(configuration.id == id)
        {
            return &configuration;
        }
    }
    return nullptr;
}

const Policy::PerformanceConfiguration& Policy::GetNormalConfiguration(bool isDocked)
{
    return Configurations[isDocked ? 1 : 0];
}

OunceClkProfile Policy::GetProfile(const Power& power)
{
    if(power.isDocked)
    {
        return OunceClkProfile_Docked;
    }

    if(!power.isCharging)
    {
        return OunceClkProfile_Handheld;
    }

    return power.isOfficial ? OunceClkProfile_HandheldChargingOfficial : OunceClkProfile_HandheldCharging;
}

std::uint32_t Policy::GetTargetHz(const Clocks& clocks, OunceClkModule module)
{
    std::uint32_t hz = clocks.chosenHz[module];
    if(!clocks.isEnabled || !hz)
    {
        return 0;
    }

    // Boost mode sets the GPU itself, and the CPU doesn't go below it
    if(clocks.configuration && clocks.configuration->isBoost &&
       (module == OunceClkModule_GPU ||
        (module == OunceClkModule_CPU && clocks.configuration->isCpuBoost && hz <= clocks.configuration->hz[module])))
    {
        return 0;
    }

    if(!clocks.power.isDocked && !clocks.power.isCharging && module != OunceClkModule_CPU)
    {
        hz = std::min(hz, GetNormalConfiguration(false).hz[module]);
    }

    const bool isHeld = clocks.isHeldByHeat || clocks.isHeldByBattery;
    return isHeld && hz > clocks.stockHz[module] ? 0 : hz;
}

OunceClkLimit Policy::GetLimit(const Clocks& clocks)
{
    const bool isBoost = clocks.configuration && clocks.configuration->isBoost;
    for(int m = 0; clocks.isEnabled && m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        const std::uint32_t targetHz = GetTargetHz(clocks, module);
        const std::uint32_t systemHz = clocks.configuration ? clocks.configuration->hz[module] : clocks.stockHz[module];
        if(clocks.chosenHz[module] <= (targetHz ? targetHz : systemHz))
        {
            continue;
        }

        if(clocks.isHeldByHeat)
        {
            return OunceClkLimit_Heat;
        }
        if(clocks.isHeldByBattery)
        {
            return OunceClkLimit_Battery;
        }
        return isBoost && module == OunceClkModule_GPU ? OunceClkLimit_BoostMode : OunceClkLimit_Charger;
    }
    return OunceClkLimit_None;
}

bool HeatHold::Update(std::int32_t temperature, std::uint32_t limit)
{
    if(!limit)
    {
        this->isHot = false;
    }
    else if(temperature != OUNCECLK_SENSOR_UNKNOWN)
    {
        const std::int32_t limitTenths = static_cast<std::int32_t>(limit) * 10;
        this->isHot = temperature >= (this->isHot ? limitTenths - HeatMargin : limitTenths);
    }
    return this->isHot;
}

void SlowCheck::Update(std::uint32_t realHz, std::uint32_t setHz)
{
    if(realHz)
    {
        const bool isSlow = realHz * 100ULL < setHz * SlowPercent;
        this->slowCount = isSlow ? std::min(this->slowCount + 1, NeededCount) : 0;
    }
}
