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

#include <atomic>
#include <cstdint>
#include <switch.h>
#include <ounceclk.h>
#include "config.h"
#include "cpu_governor.h"
#include "lock.h"
#include "policy.h"
#include "sleep_watch.h"

class ClockManager
{
  public:
    explicit ClockManager(Config* config);

    // Main loop only
    void Start();
    void Stop();
    void Tick(std::uint64_t applicationId);
    std::uint64_t GetIntervalNs();

    // Any thread
    bool GetStatus(OunceClkStatus* out);
    bool GetSensors(OunceClkSensors* out);
    std::uint32_t GetFreqs(OunceClkModule module, std::uint32_t first, std::uint32_t* out, std::uint32_t maxCount);
    void GetProfiles(std::uint64_t tid, OunceClkTitleProfileList* out);

  private:
    struct Worker
    {
        Thread thread = {};
        Event event = {};
        bool isStarted = false;
        bool hasFailed = false;
    };

    // Protected by the clock's mutex. Only good for the configuration it was made for.
    struct CpuPlan
    {
        bool isNeeded = false;
        bool isInCharge = false;
        std::uint32_t configurationId = 0;
        CpuGovernor::Range range = {};

        bool operator==(const CpuPlan& other) const = default;
    };

    struct GpuPlan
    {
        bool isNeeded = false;
        bool isInCharge = false;
        std::uint32_t configurationId = 0;
        std::uint32_t minHz = 0;
        std::uint32_t maxHz = 0;

        bool operator==(const GpuPlan& other) const = default;
    };

    // Protected by fanMutex
    struct FanPlan
    {
        bool isNeeded = false;
        OunceClkFanCurve curve = {};
        std::int32_t temperature = 0;
        std::uint64_t temperatureNs = 0;
    };

    void UpdateCpuSpeed(bool isNeeded);
    void ApplyCpu(const Policy::Clocks& clocks, const OunceClkConfigValueList& values, std::uint32_t targetHz, bool isWatched);
    void ApplyGpu(const Policy::Clocks& clocks, const OunceClkConfigValueList& values, std::uint32_t targetHz, bool isWatched);
    void ApplyMem(const Policy::Clocks& clocks, std::uint32_t targetHz);
    void ApplyFan(OunceClkFanProfile profile, std::int32_t temperature);
    bool WatchSleep();
    void ReadSensors();
    void WriteCsv();
    bool Watch();

    bool StartWorker(Worker* worker, ThreadFunc func, const char* name);
    void StopWorker(Worker* worker);
    static void CpuThreadFunc(void* arg);
    static void GpuThreadFunc(void* arg);
    static void FanThreadFunc(void* arg);
    void RunCpu();
    void RunGpu();
    void RunFan();

    Config* const config;
    std::atomic_bool isStarted = false;
    std::atomic_bool isStopping = false;

    // Main loop only
    Policy::Power power;
    std::uint32_t configurationId = 0;
    std::uint64_t powerChangeNs = 0;
    HeatHold heatHold;
    SlowCheck slowCheck;
    bool isHot = false;
    std::uint32_t lastTargetHz[OunceClkModule_EnumMax] = {};
    OunceClkFanProfile lastFanProfile = OunceClkFanProfile_Default;
    std::uint32_t realCpuHz = 0;
    std::uint64_t nextMeasureNs = 0;
    std::uint64_t nextCsvNs = 0;
    bool hasTriedGpuLoad = false;

    LockableMutex stateMutex;
    OunceClkStatus status = {};
    OunceClkSensors sensors = {};

    std::atomic<std::uint64_t> lastWatchedNs = 0;

    Worker cpuWorker;
    CpuPlan cpuPlan;
    std::atomic<std::uint8_t> cpuLoads[OUNCECLK_CORE_COUNT];

    Worker gpuWorker;
    GpuPlan gpuPlan;
    std::atomic<std::uint8_t> gpuLoad = OUNCECLK_LOAD_UNKNOWN;

    Worker fanWorker;
    LockableMutex fanMutex;
    FanPlan fanPlan;
    SleepWatch sleepWatch;
};
