/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "clock_manager.h"

#include <algorithm>
#include <cinttypes>
#include <iterator>
#include <mutex>
#include <utility>
#include "board.h"
#include "fan_control.h"
#include "gpu_governor.h"
#include "log.h"
#include "now.h"
#include "sd_card.h"

namespace
{
    constexpr std::uint64_t WatchedNs = 3000000000ULL;
    constexpr std::uint64_t CpuSpeedIntervalNs = 1000000000ULL;
    constexpr std::uint64_t SettleNs = 1000000000ULL;
    constexpr std::uint32_t LeftoverHz = 2000000U;
    constexpr std::uint64_t MaxTemperatureAgeNs = 10000000000ULL;

    constexpr std::size_t WorkerStackSize = 0x4000;
    constexpr int WorkerPriorities[] = {0x18, 0x2C};
    // Between two samples of the cores while only the overlay needs them
    constexpr std::uint64_t WatchSampleNs = 25000000ULL;

    constexpr const char* CsvPath = FILE_CONFIG_DIR "/context.csv";
    constexpr std::int64_t CsvMaxSize = 8 * 1024 * 1024;

    std::uint32_t GetStockHz(const Policy::Clocks& clocks, OunceClkModule module)
    {
        return clocks.configuration ? clocks.configuration->hz[module] : 0;
    }
}

ClockManager::ClockManager(Config* config) : config(config)
{
    this->status.applicationId = OUNCECLK_HOME_MENU_TID;
    std::fill_n(this->sensors.temps, std::size(this->sensors.temps), static_cast<std::int16_t>(OUNCECLK_SENSOR_UNKNOWN));
    this->sensors.fanRpm = OUNCECLK_FAN_RPM_UNKNOWN;
    std::fill_n(this->sensors.cpuLoad, std::size(this->sensors.cpuLoad), static_cast<std::uint8_t>(OUNCECLK_LOAD_UNKNOWN));
    this->sensors.gpuLoad = this->sensors.fan = OUNCECLK_LOAD_UNKNOWN;
    for(std::atomic<std::uint8_t>& load : this->cpuLoads)
    {
        load = OUNCECLK_LOAD_UNKNOWN;
    }
}

void ClockManager::Start()
{
    // Left over from the last run
    const Policy::PerformanceConfiguration* configuration = Policy::FindConfiguration(Board::GetPerformanceConfiguration());
    for(int m = 0; configuration && !configuration->isBoost && m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        ClockChannel& clock = Board::GetClock(module);
        std::scoped_lock lock{clock.mutex};
        const std::uint32_t hz = clock.GetHz();
        if(hz > configuration->hz[module] + LeftoverHz)
        {
            Log::Line("[mgr] %s was left at %u MHz", ounceclkFormatModule(module, true), hz / 1000000);
            clock.Hold(configuration->hz[module]);
            clock.Release(configuration->hz[module]);
        }
    }

    bool isFanControlOn = true;
    if(Board::IsFanControlOn(&isFanControlOn) && !isFanControlOn)
    {
        Log::Line("[mgr] The console's control of the fan was left off");
        Board::SetFanControl(true);
    }
    this->isStarted = true;
}

void ClockManager::Stop()
{
    this->isStopping = true;
    this->StopWorker(&this->cpuWorker);
    this->StopWorker(&this->gpuWorker);
    this->sleepWatch.Stop();
    this->StopWorker(&this->fanWorker);

    const Policy::PerformanceConfiguration* configuration = Policy::FindConfiguration(Board::GetPerformanceConfiguration());
    for(const OunceClkModule module : {OunceClkModule_GPU, OunceClkModule_MEM, OunceClkModule_CPU})
    {
        ClockChannel& clock = Board::GetClock(module);
        std::scoped_lock lock{clock.mutex};
        for(int i = 0; clock.IsHeld() && i < 5; i++)
        {
            svcSleepThread(i * 10000000LL);
            clock.Release(configuration ? configuration->hz[module] : 0);
        }
    }
}

bool ClockManager::StartWorker(Worker* worker, ThreadFunc func, const char* name)
{
    if(worker->isStarted || worker->hasFailed)
    {
        return worker->isStarted;
    }

    Result rc = eventCreate(&worker->event, true);
    if(R_SUCCEEDED(rc))
    {
        for(const int priority : WorkerPriorities)
        {
            rc = threadCreate(&worker->thread, func, this, nullptr, WorkerStackSize, priority, -2);
            if(R_SUCCEEDED(rc))
            {
                rc = threadStart(&worker->thread);
                if(R_SUCCEEDED(rc))
                {
                    worker->isStarted = true;
                    return true;
                }
                threadClose(&worker->thread);
            }
        }
        eventClose(&worker->event);
    }

    worker->hasFailed = true;
    Log::Line("[mgr] No thread for the %s: [0x%x] %04d-%04d", name, rc, R_MODULE(rc), R_DESCRIPTION(rc));
    return false;
}

void ClockManager::StopWorker(Worker* worker)
{
    if(worker->isStarted)
    {
        eventFire(&worker->event);
        threadWaitForExit(&worker->thread);
        threadClose(&worker->thread);
        eventClose(&worker->event);
        worker->isStarted = false;
    }
}

void ClockManager::CpuThreadFunc(void* arg)
{
    static_cast<ClockManager*>(arg)->RunCpu();
}

void ClockManager::GpuThreadFunc(void* arg)
{
    static_cast<ClockManager*>(arg)->RunGpu();
}

void ClockManager::FanThreadFunc(void* arg)
{
    static_cast<ClockManager*>(arg)->RunFan();
}

void ClockManager::RunCpu()
{
    ClockChannel& clock = Board::GetClock(OunceClkModule_CPU);
    CpuGovernor governor;
    std::uint64_t ticks[OUNCECLK_CORE_COUNT] = {};
    std::uint64_t idleTicks[OUNCECLK_CORE_COUNT] = {};
    std::uint32_t lastHz = 0;
    bool isReady = false;
    bool isInCharge = false;

    while(!this->isStopping)
    {
        bool isNeeded = false;
        {
            std::scoped_lock lock{clock.mutex};
            isNeeded = this->cpuPlan.isNeeded;
        }
        if(!isNeeded)
        {
            isReady = false;
            for(std::atomic<std::uint8_t>& load : this->cpuLoads)
            {
                load = OUNCECLK_LOAD_UNKNOWN;
            }
            eventWait(&this->cpuWorker.event, UINT64_MAX);
            continue;
        }

        // Only a thread on the core itself can read its idle time
        std::uint64_t elapsedNs[OUNCECLK_CORE_COUNT] = {};
        std::uint64_t idleNs[OUNCECLK_CORE_COUNT] = {};
        for(int core = 0; core < OUNCECLK_CORE_COUNT; core++)
        {
            std::uint64_t newIdleTicks = 0;
            if(R_FAILED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, BIT(core))) ||
               R_FAILED(svcGetInfo(&newIdleTicks, InfoType_IdleTickCount, INVALID_HANDLE, UINT64_MAX)))
            {
                continue;
            }

            const std::uint64_t newTicks = armGetSystemTick();
            elapsedNs[core] = armTicksToNs(newTicks - ticks[core]);
            idleNs[core] = armTicksToNs(newIdleTicks - idleTicks[core]);
            ticks[core] = newTicks;
            idleTicks[core] = newIdleTicks;
        }

        {
            std::scoped_lock lock{clock.mutex};
            const CpuPlan plan = this->cpuPlan;
            const std::uint32_t currentHz = clock.GetHz();
            if(!isReady || isInCharge != plan.isInCharge)
            {
                governor.Restart();
            }
            else if(currentHz && lastHz)
            {
                governor.AddSample(elapsedNs, idleNs, lastHz);
            }
            isReady = true;
            isInCharge = plan.isInCharge;
            lastHz = currentHz;

            if(isInCharge && currentHz)
            {
                const std::uint32_t heldHz = clock.GetHeldHz();
                const std::uint32_t targetHz = governor.GetTargetHz(heldHz ? heldHz : currentHz, plan.range, clock.GetFreqs());
                if((targetHz != heldHz || clock.HasLost(currentHz)) && Board::GetPerformanceConfiguration() == plan.configurationId)
                {
                    clock.Hold(targetHz);
                    lastHz = clock.GetHz();
                }
            }
        }

        for(int core = 0; core < OUNCECLK_CORE_COUNT; core++)
        {
            this->cpuLoads[core] = governor.GetLoad(core);
        }
        eventWait(&this->cpuWorker.event, isInCharge ? CpuGovernor::SampleIntervalNs : WatchSampleNs);
    }
}

void ClockManager::RunGpu()
{
    ClockChannel& clock = Board::GetClock(OunceClkModule_GPU);
    GpuGovernor governor;
    bool isReady = false;

    while(!this->isStopping)
    {
        {
            std::scoped_lock lock{clock.mutex};
            const GpuPlan plan = this->gpuPlan;
            if(plan.isNeeded && !isReady)
            {
                governor.Restart();
            }
            isReady = plan.isNeeded;

            if(isReady)
            {
                std::uint32_t load = 0;
                const std::uint32_t currentHz = clock.GetHz();
                if(currentHz && Board::GetGpuLoad(&load))
                {
                    governor.AddReading(load, currentHz);
                }
                else
                {
                    governor.Restart();
                }

                if(plan.isInCharge)
                {
                    const std::uint32_t heldHz = clock.GetHeldHz();
                    const std::uint32_t targetHz = governor.GetTargetHz(heldHz ? heldHz : currentHz, plan.minHz, plan.maxHz, clock.GetFreqs());
                    if((targetHz != heldHz || clock.HasLost(currentHz)) && Board::GetPerformanceConfiguration() == plan.configurationId)
                    {
                        clock.Hold(targetHz);
                    }
                }
            }
            this->gpuLoad = isReady ? governor.GetLoad() : OUNCECLK_LOAD_UNKNOWN;
        }

        eventWait(&this->gpuWorker.event, isReady ? GpuGovernor::ReadIntervalNs : UINT64_MAX);
    }
}

void ClockManager::RunFan()
{
    FanControl fan;
    while(!this->isStopping)
    {
        FanPlan plan;
        {
            std::scoped_lock lock{this->fanMutex};
            plan = this->fanPlan;
        }

        const bool isWanted = plan.isNeeded && GetNs() - plan.temperatureNs < MaxTemperatureAgeNs;
        this->sleepWatch.SetBusy(true);
        const bool isAwake = this->sleepWatch.IsAwake();
        if(isWanted && isAwake)
        {
            fan.Update(plan.curve, plan.temperature);
        }
        else
        {
            fan.Release();
        }
        this->sleepWatch.SetBusy(fan.IsHeld());
        eventWait(&this->fanWorker.event, fan.IsHeld() || (plan.isNeeded && isAwake) ? FanControl::IntervalNs : UINT64_MAX);
    }

    for(int i = 0; fan.IsHeld() && i < 20; i++)
    {
        fan.Release();
        svcSleepThread(10000000);
    }
    this->sleepWatch.SetBusy(false);
}

void ClockManager::ApplyMem(const Policy::Clocks& clocks, std::uint32_t targetHz)
{
    ClockChannel& clock = Board::GetClock(OunceClkModule_MEM);
    std::scoped_lock lock{clock.mutex};
    if(targetHz)
    {
        clock.Hold(targetHz);
    }
    else
    {
        clock.Release(GetStockHz(clocks, OunceClkModule_MEM));
    }
}

void ClockManager::ApplyCpu(const Policy::Clocks& clocks, const OunceClkConfigValueList& values, std::uint32_t targetHz, bool isWatched)
{
    ClockChannel& clock = Board::GetClock(OunceClkModule_CPU);
    if(!clock.IsOpen())
    {
        return;
    }

    const FreqTable& freqs = clock.GetFreqs();
    const bool isBoost = clocks.configuration && clocks.configuration->isBoost;

    CpuPlan plan;
    plan.configurationId = this->configurationId;
    if(clocks.isEnabled && !isBoost)
    {
        const bool hasGovernor = values.values[OunceClkConfigValue_CpuGovernor];
        const bool hasBoost = values.values[OunceClkConfigValue_AutoCpuBoost] && !clocks.isHeldByHeat && !clocks.isHeldByBattery;
        plan.range.normalHz = targetHz ? targetHz : clocks.stockHz[OunceClkModule_CPU];
        plan.range.minHz = hasGovernor ?
            std::min(freqs.GetNearestHz(values.values[OunceClkConfigValue_CpuGovernorMinMHz] * 1000000U), plan.range.normalHz) :
            plan.range.normalHz;
        plan.range.maxHz = hasBoost ? std::max(freqs.GetHighestHz(), plan.range.normalHz) : plan.range.normalHz;
        plan.isInCharge = plan.range.minHz < plan.range.normalHz || plan.range.maxHz > plan.range.normalHz;
    }
    plan.isNeeded = plan.isInCharge || isWatched;
    if(plan.isNeeded && !this->StartWorker(&this->cpuWorker, &ClockManager::CpuThreadFunc, "CPU"))
    {
        plan.isNeeded = plan.isInCharge = false;
    }

    std::scoped_lock lock{clock.mutex};
    if(plan != this->cpuPlan)
    {
        this->cpuPlan = plan;
        if(this->cpuWorker.isStarted)
        {
            eventFire(&this->cpuWorker.event);
        }
    }

    if(plan.isInCharge)
    {
        return;
    }
    if(targetHz)
    {
        clock.Hold(targetHz);
    }
    else
    {
        clock.Release(GetStockHz(clocks, OunceClkModule_CPU));
    }
}

void ClockManager::ApplyGpu(const Policy::Clocks& clocks, const OunceClkConfigValueList& values, std::uint32_t targetHz, bool isWatched)
{
    ClockChannel& clock = Board::GetClock(OunceClkModule_GPU);
    if(!clock.IsOpen())
    {
        return;
    }

    const FreqTable& freqs = clock.GetFreqs();
    const bool isBoost = clocks.configuration && clocks.configuration->isBoost;

    GpuPlan plan;
    plan.configurationId = this->configurationId;
    if(clocks.isEnabled && !isBoost && values.values[OunceClkConfigValue_GpuGovernor])
    {
        plan.maxHz = targetHz ? targetHz : clocks.stockHz[OunceClkModule_GPU];
        plan.minHz = std::min(freqs.GetNearestHz(values.values[OunceClkConfigValue_GpuGovernorMinMHz] * 1000000U), plan.maxHz);
        plan.isInCharge = plan.minHz < plan.maxHz;
    }
    plan.isNeeded = plan.isInCharge || isWatched;
    if(plan.isNeeded && !this->hasTriedGpuLoad)
    {
        this->hasTriedGpuLoad = true;
        Board::OpenGpuLoad();
    }
    if(plan.isNeeded && !this->StartWorker(&this->gpuWorker, &ClockManager::GpuThreadFunc, "GPU"))
    {
        plan.isNeeded = plan.isInCharge = false;
    }

    std::scoped_lock lock{clock.mutex};
    if(plan != this->gpuPlan)
    {
        this->gpuPlan = plan;
        if(this->gpuWorker.isStarted)
        {
            eventFire(&this->gpuWorker.event);
        }
    }

    if(plan.isInCharge)
    {
        return;
    }
    if(targetHz)
    {
        clock.Hold(targetHz);
    }
    else
    {
        clock.Release(GetStockHz(clocks, OunceClkModule_GPU));
    }
}

bool ClockManager::WatchSleep()
{
    return this->StartWorker(&this->fanWorker, &ClockManager::FanThreadFunc, "fan") &&
        this->sleepWatch.Start(&this->fanWorker.event);
}

void ClockManager::ApplyFan(OunceClkFanProfile profile, std::int32_t temperature)
{
    if(profile != this->lastFanProfile)
    {
        Log::Line("[mgr] Fan: %s", ounceclkFormatFanProfile(profile));
        this->lastFanProfile = profile;
    }

    FanPlan plan;
    plan.isNeeded = profile != OunceClkFanProfile_Default && temperature != OUNCECLK_SENSOR_UNKNOWN && this->WatchSleep();
    plan.curve = profile == OunceClkFanProfile_Custom ? this->config->GetFanCurve() : ounceclkGetFanPreset(profile);
    plan.temperature = temperature;
    plan.temperatureNs = GetNs();

    bool hasChanged = false;
    {
        std::scoped_lock lock{this->fanMutex};
        hasChanged = plan.isNeeded != this->fanPlan.isNeeded;
        this->fanPlan = plan;
    }
    if(hasChanged && this->fanWorker.isStarted)
    {
        eventFire(&this->fanWorker.event);
    }
}

void ClockManager::UpdateCpuSpeed(bool isNeeded)
{
    if(!isNeeded)
    {
        this->realCpuHz = 0;
        this->slowCheck.Reset();
        return;
    }

    const std::uint64_t now = GetNs();
    if(now < this->nextMeasureNs)
    {
        return;
    }
    this->nextMeasureNs = now + CpuSpeedIntervalNs;

    ClockChannel& clock = Board::GetClock(OunceClkModule_CPU);
    std::scoped_lock lock{clock.mutex};
    const std::uint32_t hz = clock.GetHz();
    const std::uint32_t realHz = Board::GetRealCpuHz();
    if(hz && hz == clock.GetHz())
    {
        this->realCpuHz = realHz;
        this->slowCheck.Update(realHz, hz);
    }
}

std::uint64_t ClockManager::GetIntervalNs()
{
    return this->config->GetValue(OunceClkConfigValue_PollingIntervalMs) * 1000000ULL;
}

void ClockManager::Tick(std::uint64_t applicationId)
{
    OunceClkConfigValueList values;
    this->config->GetValues(&values);
    const std::uint64_t watchedNs = this->lastWatchedNs; // Before now, or it could be later
    const std::uint64_t now = GetNs();
    const bool isOverlayOpen = watchedNs && now - watchedNs < WatchedNs;
    const std::uint32_t csvIntervalMs = values.values[OunceClkConfigValue_CsvWriteIntervalMs];
    const bool isWatched = isOverlayOpen || csvIntervalMs;
    const bool isEnabled = this->config->IsEnabled();

    const std::uint32_t lastConfigurationId = std::exchange(this->configurationId, Board::GetPerformanceConfiguration());
    const Policy::PerformanceConfiguration* configuration = Policy::FindConfiguration(this->configurationId);
    if(!configuration && this->configurationId != lastConfigurationId)
    {
        Log::Line("[mgr] Unknown performance configuration: 0x%x", this->configurationId);
    }
    const bool isDocked = configuration ? configuration->isDocked : Board::IsDocked();

    Policy::Power newPower = this->power;
    Board::UpdatePower(&newPower, isDocked);
    if(newPower != this->power)
    {
        this->powerChangeNs = now;
        Log::Line(
            "[mgr] %s, %s%s",
            newPower.isDocked ? "Docked" : "Handheld",
            !newPower.isCharging ? "on the battery" : (newPower.isEnough ? "enough power" : "not enough power"),
            newPower.isBatteryLow ? ", low battery" : ""
        );
    }

    const std::int32_t temperature = Board::GetSocTemperature();
    const bool wasHot = std::exchange(this->isHot, this->heatHold.Update(temperature, values.values[OunceClkConfigValue_ThermalLimit]));
    if(this->isHot != wasHot)
    {
        Log::Line("[mgr] %s", this->isHot ? "Too hot, back to stock clocks" : "Cool enough again");
    }

    Policy::Clocks clocks;
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        ClockChannel& clock = Board::GetClock(module);
        std::scoped_lock lock{clock.mutex};
        clocks.stockHz[module] = configuration ? Policy::GetNormalConfiguration(isDocked).hz[module] : clock.GetSystemHz();
    }
    this->UpdateCpuSpeed(isWatched);

    this->power = newPower;
    const OunceClkProfile profile = Policy::GetProfile(newPower);
    if(profile != this->status.profile || applicationId != this->status.applicationId)
    {
        Log::Line("[mgr] %016" PRIX64 ", %s", applicationId, ounceclkFormatProfile(profile, true));
    }

    clocks.isEnabled = isEnabled;
    clocks.power = newPower;
    clocks.configuration = configuration;
    clocks.isHeldByHeat = this->isHot;
    clocks.isHeldByBattery = newPower.isBatteryLow;
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        const std::uint32_t overrideHz = this->config->GetOverrideHz(module);
        const std::uint32_t hz = overrideHz ? overrideHz : this->config->GetClockHz(applicationId, module, profile);
        clocks.chosenHz[module] = hz ? Board::GetClock(module).GetFreqs().GetNearestHz(hz) : 0;
    }
    if(configuration && configuration->isCpuBoost)
    {
        const FreqTable& freqs = Board::GetClock(OunceClkModule_CPU).GetFreqs();
        const std::uint32_t boostHz = freqs.GetNearestHz(values.values[OunceClkConfigValue_CpuBoostModeMHz] * 1000000U);
        clocks.chosenHz[OunceClkModule_CPU] = std::max(clocks.chosenHz[OunceClkModule_CPU], boostHz);
    }

    std::uint32_t targetHz[OunceClkModule_EnumMax];
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        targetHz[m] = Policy::GetTargetHz(clocks, module);
        if(targetHz[m] && targetHz[m] != this->lastTargetHz[m])
        {
            Log::Line("[mgr] %s: %u.%u MHz", ounceclkFormatModule(module, true), targetHz[m] / 1000000, targetHz[m] / 100000 % 10);
        }
        else if(!targetHz[m] && this->lastTargetHz[m])
        {
            Log::Line("[mgr] %s: up to the system", ounceclkFormatModule(module, true));
        }
        this->lastTargetHz[m] = targetHz[m];
    }

    if(configuration || now - this->powerChangeNs >= SettleNs)
    {
        this->ApplyMem(clocks, targetHz[OunceClkModule_MEM]);
        this->ApplyCpu(clocks, values, targetHz[OunceClkModule_CPU], isWatched);
        this->ApplyGpu(clocks, values, targetHz[OunceClkModule_GPU], isWatched);
    }

    this->ApplyFan(isEnabled ? this->config->GetFanProfile(applicationId, profile) : OunceClkFanProfile_Default, temperature);

    OunceClkStatus newStatus = {};
    newStatus.applicationId = applicationId;
    newStatus.profile = static_cast<std::uint8_t>(profile);
    newStatus.limit = static_cast<std::uint8_t>(Policy::GetLimit(clocks));
    newStatus.realCpuHz = this->realCpuHz;
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        ClockChannel& clock = Board::GetClock(module);
        std::scoped_lock lock{clock.mutex};
        newStatus.freqs[module] = clock.GetHz();
        newStatus.overrideFreqs[module] = this->config->GetOverrideHz(module);
    }

    newStatus.flags |= isEnabled ? OunceClkStatusFlag_Enabled : 0;
    newStatus.flags |= this->slowCheck.IsSlow() ? OunceClkStatusFlag_CpuSlowed : 0;
    {
        std::scoped_lock lock{this->stateMutex};
        this->status = newStatus;
    }

    const bool needsCsv = csvIntervalMs && now >= this->nextCsvNs;
    if(isOverlayOpen || needsCsv)
    {
        this->ReadSensors();
    }
    if(needsCsv)
    {
        this->nextCsvNs = now + csvIntervalMs * 1000000ULL;
        this->WriteCsv();
    }
}

void ClockManager::ReadSensors()
{
    OunceClkSensors newSensors = {};
    const bool isWatching = this->WatchSleep();
    this->sleepWatch.SetSampling(true);
    Board::ReadSensors(&newSensors, isWatching && this->sleepWatch.IsAwake());
    this->sleepWatch.SetSampling(false);
    for(int core = 0; core < OUNCECLK_CORE_COUNT; core++)
    {
        newSensors.cpuLoad[core] = this->cpuLoads[core];
    }
    newSensors.gpuLoad = this->gpuLoad;

    std::scoped_lock lock{this->stateMutex};
    this->sensors = newSensors;
}

void ClockManager::WriteCsv()
{
    TextBuffer header;
    header.Add("uptime_ms,profile,app_tid,cpu_hz,gpu_hz,mem_hz,cpu_real_hz");
    for(int sensor = 0; sensor < OunceClkThermalSensor_EnumMax; sensor++)
    {
        header.Add(",%s_deciC", ounceclkFormatThermalSensor(static_cast<OunceClkThermalSensor>(sensor)));
    }
    for(int voltage = 0; voltage < OunceClkVoltage_EnumMax; voltage++)
    {
        header.Add(",%s_uV", ounceclkFormatVoltage(static_cast<OunceClkVoltage>(voltage)));
    }
    header.Add(",power_now_mw,power_avg_mw,gpu_load,fan,fan_rpm\n");

    TextBuffer text;
    const std::uint64_t ms = GetNs() / 1000000ULL;
    text.Add(
        "%" PRIu64 ",%s,%016" PRIX64 ",%u,%u,%u,%u",
        ms,
        ounceclkFormatProfile(static_cast<OunceClkProfile>(this->status.profile), false),
        this->status.applicationId,
        this->status.freqs[OunceClkModule_CPU],
        this->status.freqs[OunceClkModule_GPU],
        this->status.freqs[OunceClkModule_MEM],
        this->status.realCpuHz
    );
    for(const std::int16_t temperature : this->sensors.temps)
    {
        text.Add(",%d", temperature == OUNCECLK_SENSOR_UNKNOWN ? 0 : temperature);
    }
    for(const std::uint32_t uv : this->sensors.voltages)
    {
        text.Add(",%u", uv);
    }
    text.Add(",%d,%d,%u,%u,%u\n", this->sensors.power[0], this->sensors.power[1], this->sensors.gpuLoad, this->sensors.fan, this->sensors.fanRpm);

    if(!header.HasFailed() && !text.HasFailed())
    {
        SdCard::Append(CsvPath, text.GetText(), text.GetSize(), CsvMaxSize, header.GetText());
    }
}

bool ClockManager::Watch()
{
    const std::uint64_t now = GetNs();
    const std::uint64_t lastNs = this->lastWatchedNs.exchange(now);
    return !lastNs || now - lastNs >= WatchedNs;
}

bool ClockManager::GetStatus(OunceClkStatus* out)
{
    const bool isOld = this->Watch();
    std::scoped_lock lock{this->stateMutex};
    *out = this->status;
    return isOld;
}

bool ClockManager::GetSensors(OunceClkSensors* out)
{
    const bool isOld = this->Watch();
    std::scoped_lock lock{this->stateMutex};
    *out = this->sensors;
    return isOld;
}

void ClockManager::GetProfiles(std::uint64_t tid, OunceClkTitleProfileList* out)
{
    this->config->GetProfiles(tid, out);
    for(int m = 0; this->isStarted && m < OunceClkModule_EnumMax; m++)
    {
        const FreqTable& freqs = Board::GetClock(static_cast<OunceClkModule>(m)).GetFreqs();
        for(auto& profile : out->mhzMap)
        {
            if(profile[m] && freqs.count)
            {
                profile[m] = static_cast<std::uint16_t>(freqs.GetNearestHz(profile[m] * 1000000U) / 1000000U);
            }
        }
    }
}

std::uint32_t ClockManager::GetFreqs(OunceClkModule module, std::uint32_t first, std::uint32_t* out, std::uint32_t maxCount)
{
    const FreqTable& freqs = Board::GetClock(module).GetFreqs();
    const std::uint32_t count = this->isStarted ? freqs.count : 0;
    for(std::uint32_t i = 0; i < maxCount; i++)
    {
        out[i] = first < count && i < count - first ? freqs.list[first + i] : 0;
    }
    return count;
}
