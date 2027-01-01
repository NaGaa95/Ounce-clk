#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <switch.h>
#include <ounceclk.h>
#include "simulation.h"

// A simulated Switch 2
class Console
{
  public:
    static Console& Get();

    void SetDocked(bool isDocked);
    void SetCharger(bool isConnected, bool isStrong); // Undocked
    void SetApplication(std::uint64_t programId);     // 0 for the HOME Menu
    void SetBoostMode(int mode);                      // 0: none, 1: CPU, 2: only save power
    void SetGpuLoad(std::uint32_t neededMHz);
    void SetCoreLoad(int core, std::uint32_t neededMHz);

    std::uint32_t GetMHz(OunceClkModule module) const { return this->hz[module] / 1000000; }
    std::uint32_t GetSystemHz(OunceClkModule module) const;
    std::uint32_t GetRealCpuHz() const;
    std::uint64_t GetIdleNs(int core);
    std::uint32_t GetConfigurationId() const;

    // The system sets systemFanLevel about once a second. The fan slows down at once, but takes a while to speed up.
    float GetFanLevel();
    float GetActualFanLevel();
    void SetFanLevel(float level);

    std::uint64_t SetPowerState(PscPmState state);

    void SetClock(OunceClkModule module, std::uint32_t hz);

    bool isDocked = false;
    bool isCharging = false;
    bool isEnough = false;
    bool isOfficial = false;
    bool isSlowedAnyway = false;
    bool isBatteryLow = false;
    bool isConfigurationKnown = true;
    std::int32_t temperature = 400;
    int boostMode = 0;
    std::uint64_t applicationId = 0;
    std::uint32_t allowedCores = 0xFF;

    std::uint32_t hz[OunceClkModule_EnumMax];
    std::uint32_t neededGpuMHz = 0;
    bool isGpuLoadBroken = false;
    bool isClockBroken[OunceClkModule_EnumMax] = {};
    std::uint32_t coreMHz[OUNCECLK_CORE_COUNT] = {};
    int setCounts[OunceClkModule_EnumMax] = {};

    float systemFanLevel = 0.3f;
    bool isFanControlOn = true;
    bool isFanControlFixed = false;
    bool isFanBroken = false;
    bool isFanSpeedBroken = false;
    int fanSetCount = 0;
    int wrongFanLevelCount = 0;
    int lateFanCallCount = 0;
    int wrongAnswerCount = 0;

    PscPmState powerState = PscPmState_Awake;
    bool isPowerServiceBroken = false;
    bool hasPowerModule = false;
    bool isPowerStateAnswered = true;
    int powerSessionCount = 0;

    std::function<void(OunceClkModule, std::uint32_t)> beforeSet;
    std::function<void()> afterSet;

    struct File
    {
        std::string content;
        std::uint64_t modifiedTime;
    };
    std::map<std::string, File> files;
    bool isCardBroken = false;
    bool isFileBusy = false;
    std::uint64_t cardNs = 2 * Simulation::Ms;
    int writeCount = 0;

    std::uint64_t pluginProgramId = 0x0400000000000012ULL;
    bool canSeeFuses = false;
    std::uint32_t fuses[0x400] = {};
    int mappingCount = 0;

    int busyRestartCount = 0;
    bool isRestartDropped = false;
    int restartRequestCount = 0;
    int openSessionCount = 0;

  private:
    Console();
    void ApplyConfiguration();
    void Advance();

    void AdvanceFan();
    float fanLevel = 0.0f;
    float actualFanLevel = 0.0f;
    std::uint64_t fanNs = 0;
    std::uint64_t nextFanNs = 0;

    std::uint64_t idleNs[OUNCECLK_CORE_COUNT] = {};
    std::uint64_t lastNs = 0;
};

namespace Plugin
{
    int Main();

    void Start(int (*main)() = Main);
    void Stop();
    bool IsRunning();
    Result Call(std::uint32_t cmd, const void* in, std::size_t inSize, void* out, std::size_t outSize);
}
