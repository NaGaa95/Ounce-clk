#pragma once

#include <cstdint>
#include <ounceclk.h>

namespace Policy
{
    struct PerformanceConfiguration
    {
        std::uint32_t id;
        bool isDocked;
        bool isBoost;    // Lowers the GPU
        bool isCpuBoost; // Also raises the CPU
        std::uint32_t hz[OunceClkModule_EnumMax];
    };

    const PerformanceConfiguration* FindConfiguration(std::uint32_t id);
    const PerformanceConfiguration& GetNormalConfiguration(bool isDocked);

    struct Power
    {
        bool isDocked = false;
        bool isCharging = false;
        bool isOfficial = false;
        bool isEnough = false;
        bool isBatteryLow = false;

        bool operator==(const Power& other) const = default;
    };

    OunceClkProfile GetProfile(const Power& power);

    struct Clocks
    {
        bool isEnabled = false;
        Power power;
        const PerformanceConfiguration* configuration = nullptr;
        std::uint32_t stockHz[OunceClkModule_EnumMax] = {};
        std::uint32_t chosenHz[OunceClkModule_EnumMax] = {};
        bool isHeldByHeat = false;
        bool isHeldByBattery = false;
    };

    std::uint32_t GetTargetHz(const Clocks& clocks, OunceClkModule module);
    OunceClkLimit GetLimit(const Clocks& clocks);
}

class HeatHold
{
  public:
    bool Update(std::int32_t temperature, std::uint32_t limit);

  private:
    bool isHot = false;
};

// Whether the console slows the CPU down below its clock
class SlowCheck
{
  public:
    void Update(std::uint32_t realHz, std::uint32_t setHz);
    void Reset() { this->slowCount = 0; }
    bool IsSlow() const { return this->slowCount >= NeededCount; }

  private:
    static constexpr int NeededCount = 3;

    int slowCount = 0;
};
