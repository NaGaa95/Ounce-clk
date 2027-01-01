/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "board.h"

#include <algorithm>
#include <cmath>
#include <switch.h>
#include "fuel_gauge.h"
#include "gpu_load.h"
#include "log.h"
#include "now.h"
#include "regulator.h"
#include "service_guard.h"

namespace
{
    constexpr std::uint64_t RetryIntervalNs = 60000000000ULL;
    constexpr std::uint64_t PowerIntervalNs = 1000000000ULL;
    constexpr std::uint64_t DockedIntervalNs = 3000000000ULL;
    constexpr std::uint32_t FanDeviceCode = 0x3D000001U;

    constexpr std::uint32_t GetCurrentPerformanceConfigurationCmd = 7; // apm:sys
    constexpr std::uint32_t GetPerformanceModeCmd = 1;                 // apm
    constexpr std::uint32_t GetRpmCmd = 1;                             // fan
    constexpr std::uint32_t GetRotationSpeedLevelCmd = 1;              // IController of fan

    ClockChannel g_clocks[OunceClkModule_EnumMax] = {
        ClockChannel(OunceClkModule_CPU),
        ClockChannel(OunceClkModule_GPU),
        ClockChannel(OunceClkModule_MEM),
    };

    bool g_hasClocks = false;
    bool g_hasPsm = false;
    bool g_hasTs = false;
    bool g_hasTc = false;
    bool g_hasFan = false;
    bool g_hasFanController = false;
    FanController g_fanController;
    FuelGauge g_fuelGauge;
    GpuLoad g_gpuLoad;
    Regulator g_regulators[OunceClkVoltage_EnumMax];
    constexpr std::uint32_t RegulatorCodes[OunceClkVoltage_EnumMax] = {
        Regulator::Cpu,
        Regulator::Gpu,
        Regulator::Soc,
        Regulator::Vdd2,
        Regulator::Vddq,
    };

    struct TemperatureSensor
    {
        std::uint32_t deviceCode;
        TsSession session = {};
        bool isOpen = false;
        std::uint64_t retryNs = 0;

        std::int32_t Get()
        {
            if(!g_hasTs || !this->deviceCode)
            {
                return OUNCECLK_SENSOR_UNKNOWN;
            }

            const std::uint64_t now = GetNs();
            if(!this->isOpen)
            {
                if(now < this->retryNs)
                {
                    return OUNCECLK_SENSOR_UNKNOWN;
                }
                this->retryNs = now + RetryIntervalNs;
                if(R_FAILED(tsOpenSession(&this->session, this->deviceCode)))
                {
                    return OUNCECLK_SENSOR_UNKNOWN;
                }
                this->isOpen = true;
            }

            float celsius = 0.0f;
            if(R_FAILED(tsSessionGetTemperature(&this->session, &celsius)))
            {
                this->Close();
                return OUNCECLK_SENSOR_UNKNOWN;
            }
            return celsius > -50.0f && celsius < 200.0f ? static_cast<std::int32_t>(celsius * 10.0f) : OUNCECLK_SENSOR_UNKNOWN;
        }

        void Close()
        {
            if(this->isOpen)
            {
                this->isOpen = false;
                tsSessionClose(&this->session);
            }
        }
    };

    TemperatureSensor g_temperatures[OunceClkThermalSensor_EnumMax] = {
        {TsDeviceCode_LocationExternal},
        {TsDeviceCode_LocationInternal},
        {0},           // Skin (tc)
        {0x41000401U}, // CPU
        {0x41000402U}, // GPU
        {0x41000403U}, // SOC0
        {0x41000404U}, // SOC1
        {0},           // Battery (psm)
    };

    Result AskFanRpm(std::uint32_t* out)
    {
        const std::uint32_t deviceCode = FanDeviceCode;
        return serviceDispatchInOut(fanGetServiceSession(), GetRpmCmd, deviceCode, *out);
    }

    // Never keep these open, games need one of the few sessions
    Result AskPerformanceService(const char* name, std::uint32_t cmd, std::uint32_t* out)
    {
        Service service;
        Result rc = smGetService(&service, name);
        if(R_SUCCEEDED(rc))
        {
            rc = serviceDispatchOut(&service, cmd, *out);
            serviceClose(&service);
        }
        return rc;
    }

    bool g_hasPerformanceConfiguration = false;
    bool g_hasPerformanceMode = false;

    Result AskConfiguration(std::uint32_t* out)
    {
        return AskPerformanceService("apm:sys", GetCurrentPerformanceConfigurationCmd, out);
    }

    Result AskMode(std::uint32_t* out)
    {
        return AskPerformanceService("apm", GetPerformanceModeCmd, out);
    }
}

void Board::Initialize()
{
    g_hasClocks = R_SUCCEEDED(ServiceGuard::Open("clkrst", clkrstInitialize));
    for(int m = 0; g_hasClocks && m < OunceClkModule_EnumMax; m++)
    {
        const Result rc = g_clocks[m].Open();
        if(R_FAILED(rc))
        {
            Log::Line("[clk] %s can't be opened: [0x%x] %04d-%04d", ounceclkFormatModule(static_cast<OunceClkModule>(m), true), rc, R_MODULE(rc), R_DESCRIPTION(rc));
        }
    }

    g_hasPsm = R_SUCCEEDED(ServiceGuard::Open("psm", psmInitialize));
    g_hasTs = R_SUCCEEDED(ServiceGuard::Open("ts", tsInitialize));
    g_hasFan = R_SUCCEEDED(ServiceGuard::Open("fan", fanInitialize));
    g_hasFanController = g_hasFan && R_SUCCEEDED(fanOpenController(&g_fanController, FanDeviceCode));
    g_hasTc = R_SUCCEEDED(ServiceGuard::Open("tc", tcInitialize));
    ServiceGuard::Open("i2c", [] { return g_fuelGauge.Open(); });

    if(R_SUCCEEDED(ServiceGuard::Open("rgltr", Regulator::InitializeService)))
    {
        for(int voltage = 0; voltage < OunceClkVoltage_EnumMax; voltage++)
        {
            const Result rc = g_regulators[voltage].Open(RegulatorCodes[voltage]);
            if(R_FAILED(rc))
            {
                Log::Line("[srv] No voltage of %s: [0x%x]", ounceclkFormatVoltage(static_cast<OunceClkVoltage>(voltage)), rc);
            }
        }
    }

    g_hasPerformanceConfiguration = R_SUCCEEDED(ServiceGuard::Open("apm:sys", [] { std::uint32_t id = 0; return AskConfiguration(&id); }));
    g_hasPerformanceMode = R_SUCCEEDED(ServiceGuard::Open("apm", [] { std::uint32_t mode = 0; return AskMode(&mode); }));
}

void Board::Exit()
{
    for(Regulator& regulator : g_regulators)
    {
        regulator.Close();
    }
    Regulator::ExitService();
    g_fuelGauge.Close();
    g_gpuLoad.Close();

    if(g_hasFanController)
    {
        fanControllerClose(&g_fanController);
    }
    if(g_hasFan)
    {
        fanExit();
    }
    if(g_hasTc)
    {
        tcExit();
    }

    for(TemperatureSensor& sensor : g_temperatures)
    {
        sensor.Close();
    }
    if(g_hasTs)
    {
        tsExit();
    }
    if(g_hasPsm)
    {
        psmExit();
    }

    for(ClockChannel& clock : g_clocks)
    {
        clock.Close();
    }
    if(g_hasClocks)
    {
        clkrstExit();
    }
}

ClockChannel& Board::GetClock(OunceClkModule module)
{
    return g_clocks[module];
}

std::uint32_t Board::GetPerformanceConfiguration()
{
    std::uint32_t id = 0;
    return g_hasPerformanceConfiguration && R_SUCCEEDED(AskConfiguration(&id)) ? id : 0;
}

bool Board::IsDocked()
{
    static bool isDocked = false;
    static std::uint64_t nextNs = 0;

    const std::uint64_t now = GetNs();
    if(now >= nextNs && g_hasPerformanceMode)
    {
        nextNs = now + DockedIntervalNs;
        std::uint32_t mode = 0;
        if(R_SUCCEEDED(AskMode(&mode)))
        {
            isDocked = mode == ApmPerformanceMode_Boost;
        }
    }
    return isDocked;
}

void Board::UpdatePower(Policy::Power* power, bool isDocked)
{
    power->isDocked = isDocked;

    PsmChargerType charger = PsmChargerType_Unconnected;
    bool isEnough = false;
    if(g_hasPsm && R_SUCCEEDED(psmGetChargerType(&charger)) && R_SUCCEEDED(psmIsEnoughPowerSupplied(&isEnough)))
    {
        power->isCharging = charger == PsmChargerType_EnoughPower || charger == PsmChargerType_LowPower;
        power->isOfficial = charger == PsmChargerType_EnoughPower;
        power->isEnough = power->isCharging && isEnough;
    }

    PsmBatteryVoltageState state = PsmBatteryVoltageState_Normal;
    if(g_hasPsm && R_SUCCEEDED(psmGetBatteryVoltageState(&state)))
    {
        power->isBatteryLow = state <= PsmBatteryVoltageState_NoPerformanceBoost && !power->isEnough;
    }
}

std::int32_t Board::GetSocTemperature()
{
    return g_temperatures[OunceClkThermalSensor_SOC].Get();
}

std::uint32_t Board::GetRealCpuHz()
{
    constexpr std::uint64_t Rounds = 3000;
    constexpr std::uint64_t CyclesPerRound = 64;
    constexpr int Runs = 3;

    const auto getOwnTicks = []
    {
        std::uint64_t ticks = 0;
        return R_SUCCEEDED(svcGetInfo(&ticks, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, TickCountInfo_Total)) ? ticks : 0;
    };

    std::uint64_t fastestTicks = UINT64_MAX;
    for(int run = 0; run < Runs; run++)
    {
        const std::uint64_t ownStart = getOwnTicks();
        const std::uint64_t start = armGetSystemTick();
        std::uint64_t chain = 0;
        for(std::uint64_t round = 0; round < Rounds; round++)
        {
            // Additions that depend on each other take one cycle each
            __asm__ volatile(".rept %c1\n add %0, %0, #1\n .endr" : "+r"(chain) : "i"(CyclesPerRound));
        }
        const std::uint64_t ticks = armGetSystemTick() - start;
        const std::uint64_t ownTicks = getOwnTicks() - ownStart;
        fastestTicks = std::min({fastestTicks, ticks, ownTicks ? ownTicks : ticks});
    }
    return static_cast<std::uint32_t>(Rounds * CyclesPerRound * armGetSystemTickFreq() / fastestTicks);
}

void Board::OpenGpuLoad()
{
    ServiceGuard::Open("nvdrv:t", [] { return g_gpuLoad.Open(); });
}

bool Board::GetGpuLoad(std::uint32_t* out)
{
    return g_gpuLoad.Get(out);
}

// fanControllerGetRotationSpeedLevel() returns the actual speed, not what was set
bool Board::GetFanLevel(float* out)
{
    return g_hasFanController && R_SUCCEEDED(serviceDispatchOut(&g_fanController.s, GetRotationSpeedLevelCmd, *out)) && std::isfinite(*out);
}

bool Board::SetFanLevel(float level)
{
    return g_hasFanController && R_SUCCEEDED(fanControllerSetRotationSpeedLevel(&g_fanController, level));
}

bool Board::IsFanControlOn(bool* out)
{
    return g_hasTc && R_SUCCEEDED(tcIsFanControlEnabled(out));
}

bool Board::SetFanControl(bool isOn)
{
    return g_hasTc && R_SUCCEEDED(isOn ? tcEnableFanControl() : tcDisableFanControl());
}

void Board::ReadSensors(OunceClkSensors* out, bool canUseFanAndTc)
{
    for(int sensor = 0; sensor < OunceClkThermalSensor_EnumMax; sensor++)
    {
        out->temps[sensor] = static_cast<std::int16_t>(g_temperatures[sensor].Get());
    }

    s32 skinMilliC = 0;
    if(canUseFanAndTc && g_hasTc && R_SUCCEEDED(tcGetSkinTemperatureMilliC(&skinMilliC)) && skinMilliC > 0)
    {
        out->temps[OunceClkThermalSensor_Skin] = static_cast<std::int16_t>(std::min(skinMilliC / 100, 2000));
    }

    PsmBatteryChargeInfoFields battery = {};
    if(g_hasPsm && R_SUCCEEDED(psmGetBatteryChargeInfoFields(&battery)))
    {
        out->temps[OunceClkThermalSensor_Battery] =
            static_cast<std::int16_t>(std::clamp(static_cast<std::int32_t>(battery.temperature_celcius) / 100, -500, 2000));
    }

    for(int voltage = 0; voltage < OunceClkVoltage_EnumMax; voltage++)
    {
        out->voltages[voltage] = g_regulators[voltage].GetVoltage();
    }

    static std::int32_t power[OunceClkPowerSensor_EnumMax] = {};
    static std::uint64_t nextPowerNs = 0;
    const std::uint64_t now = GetNs();
    if(now >= nextPowerNs)
    {
        nextPowerNs = now + PowerIntervalNs;
        if(!g_fuelGauge.GetPower(&power[OunceClkPowerSensor_Now], &power[OunceClkPowerSensor_Avg]))
        {
            power[OunceClkPowerSensor_Now] = power[OunceClkPowerSensor_Avg] = 0;
        }
    }
    std::copy_n(power, static_cast<int>(OunceClkPowerSensor_EnumMax), out->power);

    float level = 0.0f;
    out->fan = canUseFanAndTc && Board::GetFanLevel(&level) ? static_cast<std::uint8_t>(std::lround(std::clamp(level * 100.0f, 0.0f, 100.0f))) : OUNCECLK_LOAD_UNKNOWN;

    std::uint32_t rpm = 0;
    out->fanRpm = canUseFanAndTc && g_hasFan && R_SUCCEEDED(AskFanRpm(&rpm)) ? static_cast<std::uint16_t>(std::min(rpm, OUNCECLK_FAN_RPM_UNKNOWN - 1U)) : OUNCECLK_FAN_RPM_UNKNOWN;
}
