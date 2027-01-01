// The whole plugin on a simulated console
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "console.h"
#include "fan_control.h"
#include "test.h"

using namespace Simulation;

namespace
{
    constexpr std::uint64_t Game = 0x0400486024DEC000ULL;
    constexpr std::uint64_t OtherGame = 0x0100B8E016F76000ULL;
    constexpr std::uint64_t SettleNs = 1500 * Ms;
    const std::string ConfigPath = "/config/Ounce-clk/config.ini";

    Console& console = Console::Get();

    template<typename T>
    T Get(std::uint32_t cmd)
    {
        T out;
        CHECK_EQUAL(Plugin::Call(cmd, nullptr, 0, &out, sizeof(out)), 0);
        return out;
    }

    OunceClkStatus GetStatus() { return Get<OunceClkStatus>(OunceClkIpcCmd_GetStatus); }
    bool HasFlag(std::uint32_t flag) { return GetStatus().flags & flag; }

    void SetProfiles(std::uint64_t tid, const std::function<void(OunceClkTitleProfileList&)>& change)
    {
        OunceClkTitleProfileList profiles;
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_GetProfiles, &tid, sizeof(tid), &profiles, sizeof(profiles)), 0);
        CHECK_EQUAL(profiles.tid, tid);
        change(profiles);
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_SetProfiles, &profiles, sizeof(profiles), nullptr, 0), 0);
    }

    void SetClock(std::uint64_t tid, OunceClkProfile profile, OunceClkModule module, std::uint16_t mhz)
    {
        SetProfiles(tid, [=](OunceClkTitleProfileList& profiles) { profiles.mhzMap[profile][module] = mhz; });
    }

    void SetFanProfile(std::uint64_t tid, OunceClkProfile profile, std::uint32_t fanProfile)
    {
        SetProfiles(tid, [=](OunceClkTitleProfileList& profiles) { profiles.fanProfiles[profile] = static_cast<std::uint8_t>(fanProfile); });
    }

    void SetValue(OunceClkConfigValue value, std::uint32_t input)
    {
        const OunceClkIpc_SetConfigValue_Args args = {value, input};
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_SetConfigValue, &args, sizeof(args), nullptr, 0), 0);
    }

    void SetOverride(OunceClkModule module, std::uint32_t mhz)
    {
        const OunceClkIpc_SetOverride_Args args = {module, mhz * 1000000};
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_SetOverride, &args, sizeof(args), nullptr, 0), 0);
    }

    void SetEnabled(std::uint32_t isEnabled)
    {
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_SetEnabled, &isEnabled, sizeof(isEnabled), nullptr, 0), 0);
    }

    void SetFanCurve(const OunceClkFanCurve& curve)
    {
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_SetFanCurve, &curve, sizeof(curve), nullptr, 0), 0);
    }

    std::uint32_t GetChosenMHz(const OunceClkStatus& status, OunceClkModule module)
    {
        OunceClkTitleProfileList profiles;
        const std::uint64_t tid = status.applicationId;
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_GetProfiles, &tid, sizeof(tid), &profiles, sizeof(profiles)), 0);
        const bool isCharging = status.profile != OunceClkProfile_Docked && status.profile != OunceClkProfile_Handheld;
        std::uint32_t mhz = status.overrideFreqs[module] / 1000000;
        mhz = mhz ? mhz : profiles.mhzMap[status.profile][module];
        mhz = mhz || !isCharging ? mhz : profiles.mhzMap[OunceClkProfile_HandheldCharging][module];
        return mhz || !isCharging ? mhz : profiles.mhzMap[OunceClkProfile_Handheld][module];
    }

    OunceClkFanProfile GetFanProfile(const OunceClkStatus& status, const OunceClkConfigValueList& values)
    {
        OunceClkTitleProfileList profiles;
        const std::uint64_t tid = status.applicationId;
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_GetProfiles, &tid, sizeof(tid), &profiles, sizeof(profiles)), 0);
        const std::uint8_t* const fans = profiles.fanProfiles;
        std::uint32_t fan = fans[status.profile];
        if(!fan && status.profile != OunceClkProfile_Docked)
        {
            fan = fans[OunceClkProfile_HandheldCharging] && status.profile != OunceClkProfile_Handheld ?
                fans[OunceClkProfile_HandheldCharging] : fans[OunceClkProfile_Handheld];
        }
        return static_cast<OunceClkFanProfile>(fan ? fan : values.values[OunceClkConfigValue_FanProfile]);
    }

    std::uint32_t GetFanShare(float level, int seconds)
    {
        int count = 0;
        for(int i = 0; i < seconds * 200; i++)
        {
            count += std::fabs(console.GetActualFanLevel() - level) < 0.015f;
            Sleep(5 * Ms);
        }
        return static_cast<std::uint32_t>(count / (seconds * 2));
    }

    void CheckClocks(std::uint32_t cpu, std::uint32_t gpu, std::uint32_t mem, int line)
    {
        const std::uint32_t expected[] = {cpu, gpu, mem};
        for(int module = 0; module < OunceClkModule_EnumMax; module++)
        {
            const std::uint32_t mhz = console.GetMHz(static_cast<OunceClkModule>(module));
            if(mhz != expected[module])
            {
                std::fprintf(stderr, "    line %d: %s runs at %u and not %u MHz\n", line,
                    ounceclkFormatModule(static_cast<OunceClkModule>(module), true), mhz, expected[module]);
                g_failedChecks++;
            }
        }
    }
    #define CHECK_CLOCKS(cpu, gpu, mem) CheckClocks(cpu, gpu, mem, __LINE__)

    void CheckSystemClocks(int line)
    {
        CheckClocks(console.GetSystemHz(OunceClkModule_CPU) / 1000000, console.GetSystemHz(OunceClkModule_GPU) / 1000000,
            console.GetSystemHz(OunceClkModule_MEM) / 1000000, line);
    }
    #define CHECK_SYSTEM_CLOCKS() CheckSystemClocks(__LINE__)

    void Start(const char* config = "")
    {
        if(*config)
        {
            console.files[ConfigPath] = {config, 1};
        }
        Plugin::Start();
        Sleep(SettleNs);
    }

    // The console has to be left as it was
    void Stop()
    {
        Plugin::Stop();
        CHECK(!Plugin::IsRunning());
        CHECK_EQUAL(GetThreadCount(), 1);
        CHECK(console.isFanControlOn);
        CHECK_EQUAL(console.wrongFanLevelCount, 0);
        CHECK_EQUAL(console.lateFanCallCount, 0);
        CHECK_EQUAL(console.wrongAnswerCount, 0);
        CHECK_EQUAL(console.powerSessionCount, 0);
        CHECK(!console.hasPowerModule);
        CHECK_SYSTEM_CLOCKS();
    }
}

TEST(NothingChangesByItself)
{
    Start();
    for(int i = 0; i < 3; i++)
    {
        CHECK_SYSTEM_CLOCKS();
        console.SetApplication(Game);
        Sleep(SettleNs);
        CHECK_SYSTEM_CLOCKS();
        console.SetDocked(i % 2 == 0);
        Sleep(SettleNs);
        CHECK_SYSTEM_CLOCKS();
        console.SetApplication(0);
        Sleep(SettleNs);
    }
    CHECK(HasFlag(OunceClkStatusFlag_Enabled));
    for(const int count : console.setCounts)
    {
        CHECK_EQUAL(count, 0);
    }
    CHECK_EQUAL(console.fanSetCount, 0);
    CHECK(!console.hasPowerModule);
    Stop();
}

TEST(LeftoverClocksGoBack)
{
    console.SetClock(OunceClkModule_CPU, 1702400000);
    console.SetClock(OunceClkModule_GPU, 1389750000);
    console.SetClock(OunceClkModule_MEM, 3200000000U);
    console.isFanControlOn = false;
    Start();
    CHECK_SYSTEM_CLOCKS();
    CHECK(console.isFanControlOn);
    Stop();
}

TEST(ProfilesOfTitles)
{
    Start();
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1702);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_GPU, 1224);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_CPU, 1408);
    SetClock(OUNCECLK_HOME_MENU_TID, OunceClkProfile_Docked, OunceClkModule_CPU, 1305);
    CHECK_SYSTEM_CLOCKS();

    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    CHECK_EQUAL(GetStatus().applicationId, Game);

    console.SetDocked(true);
    Sleep(SettleNs);
    CHECK_CLOCKS(1408, 1224, 3200);
    CHECK_EQUAL(GetStatus().profile, OunceClkProfile_Docked);

    console.SetApplication(0);
    Sleep(SettleNs);
    CHECK_CLOCKS(1305, 1007, 3200);
    CHECK_EQUAL(GetStatus().applicationId, OUNCECLK_HOME_MENU_TID);

    console.SetApplication(OtherGame);
    Sleep(SettleNs);
    CHECK_SYSTEM_CLOCKS();

    SetOverride(OunceClkModule_CPU, 1203);
    Sleep(100 * Ms);
    CHECK_CLOCKS(1203, 1007, 3200);
    SetOverride(OunceClkModule_CPU, 0);
    Sleep(SettleNs);
    CHECK_SYSTEM_CLOCKS();

    console.SetApplication(Game);
    SetEnabled(0);
    Sleep(SettleNs);
    CHECK_SYSTEM_CLOCKS();
    SetEnabled(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1408, 1224, 3200);

    CHECK(console.files[ConfigPath].content.find("docked_cpu=1408") != std::string::npos);
    CHECK(console.files[ConfigPath].content.find("[0400486024DEC000]") != std::string::npos);
    Stop();
}

TEST(TheFileIsReadAgain)
{
    Start("[0400486024DEC000]\nhandheld_cpu=1203\n");
    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_CLOCKS(1203, 561, 2133);
    console.files[ConfigPath] = {"[0400486024DEC000]\nhandheld_cpu=1408\n", 99999};
    Sleep(4 * Sec);
    CHECK_CLOCKS(1408, 561, 2133);

    console.isCardBroken = true;
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1702);
    Sleep(30 * Sec);
    CHECK_CLOCKS(1702, 561, 2133);
    console.isCardBroken = false;
    Sleep(15 * Sec);
    CHECK(console.files[ConfigPath].content.find("1702") != std::string::npos);
    Stop();
}

TEST(TheLogNeedsAFlag)
{
    const std::string logPath = "/config/Ounce-clk/log.txt";
    Start();
    console.SetApplication(Game);
    Sleep(6 * Sec);
    CHECK(!console.files.contains(logPath));
    console.files["/config/Ounce-clk/log.flag"] = {"", 1};
    Sleep(6 * Sec);
    console.SetApplication(0);
    Sleep(SettleNs);
    CHECK(console.files[logPath].content.find("[mgr]") != std::string::npos);
    const std::size_t size = console.files[logPath].content.size();
    console.files.erase("/config/Ounce-clk/log.flag");
    Sleep(6 * Sec);
    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_EQUAL(console.files[logPath].content.size(), size);
    Stop();
}

TEST(ChangesAreSavedTogether)
{
    Start();
    const int writeCount = console.writeCount;
    for(std::uint32_t mhz = 409; mhz < 440; mhz++)
    {
        SetValue(OunceClkConfigValue_CpuGovernorMinMHz, mhz);
        Sleep(50 * Ms);
    }
    Sleep(3 * Sec);
    CHECK_EQUAL(console.writeCount, writeCount + 1);
    SetValue(OunceClkConfigValue_CpuGovernorMinMHz, 500);
    Stop();
    CHECK(console.files[ConfigPath].content.find("cpu_governor_min_mhz=500") != std::string::npos);
}

TEST(BoostModeIsUpToTheSystem)
{
    Start();
    console.SetApplication(Game);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);
    console.SetBoostMode(0);
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 561, 2133);

    // Boost mode that only saves power
    console.SetBoostMode(2);
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 306, 2133);

    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1305);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_GPU, 1122);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_MEM, 3750);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1702);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 306, 2133);

    console.SetDocked(true);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 3750);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_BoostMode);
    console.SetBoostMode(0);
    Sleep(SettleNs);
    CHECK_CLOCKS(998, 1122, 3750);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);
    Stop();
}

TEST(TheSystemIsFaster)
{
    // The system changes the clock right after the plugin
    Start();
    console.SetApplication(Game);
    int resetCount = 2;
    console.afterSet = [&resetCount]
    {
        if(resetCount)
        {
            resetCount--;
            console.SetClock(OunceClkModule_CPU, 1100800000);
        }
    };
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1702);
    Sleep(3 * Sec);
    CHECK_EQUAL(resetCount, 0);
    CHECK_CLOCKS(1702, 561, 2133);

    console.afterSet = [] { console.hz[OunceClkModule_MEM] = 2666000000U; };
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_MEM, 1600);
    Sleep(5 * Sec);
    const int setCount = console.setCounts[OunceClkModule_MEM];
    CHECK(setCount < 8);
    Sleep(20 * Sec);
    CHECK_EQUAL(console.setCounts[OunceClkModule_MEM], setCount);
    console.afterSet = nullptr;
    Stop();
}

TEST(TheBatterySetsALimit)
{
    Start("[0400486024DEC000]\nhandheld_cpu=1702\nhandheld_gpu=1007\nhandheld_mem=3200\nhandheld_charging_gpu=1007\nhandheld_charging_mem=3200\n");
    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    CHECK_EQUAL(console.GetRealCpuHz(), 1702400000);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_GPU, 1389);
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_MEM, 3750);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    SetOverride(OunceClkModule_GPU, 1007);
    SetOverride(OunceClkModule_MEM, 3200);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_Charger);
    console.SetCharger(true, false);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 1007, 3200);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);
    console.SetCharger(false, false);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_Charger);
    SetOverride(OunceClkModule_GPU, 0);
    SetOverride(OunceClkModule_MEM, 0);

    SetValue(OunceClkConfigValue_GpuGovernor, 1);
    SetValue(OunceClkConfigValue_GpuGovernorMinMHz, 1007);
    console.SetGpuLoad(1000);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    SetValue(OunceClkConfigValue_GpuGovernorMinMHz, 306);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    SetValue(OunceClkConfigValue_GpuGovernor, 0);

    console.SetCharger(true, false);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 1007, 3200);
    CHECK_EQUAL(console.GetRealCpuHz(), 1702400000);
    CHECK_EQUAL(GetStatus().profile, OunceClkProfile_HandheldCharging);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    console.SetCharger(true, true);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 1007, 3200);
    CHECK_EQUAL(GetStatus().profile, OunceClkProfile_HandheldChargingOfficial);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    console.SetCharger(false, false);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);

    console.isBatteryLow = true;
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 561, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_Battery);
    Stop();
}

TEST(ASlowCpuIsMarked)
{
    Start("[0400486024DEC000]\nhandheld_cpu=1702\nhandheld_charging_gpu=1007\nhandheld_charging_mem=3200\n");
    console.SetCharger(true, false);
    console.SetApplication(Game);
    const auto watch = [] { for(int i = 0; i < 6; i++) { GetStatus(); Sleep(Sec); } };
    watch();
    CHECK(!HasFlag(OunceClkStatusFlag_CpuSlowed));

    console.isSlowedAnyway = true;
    watch();
    CHECK(HasFlag(OunceClkStatusFlag_CpuSlowed));
    CHECK_EQUAL(GetStatus().realCpuHz, 851200000);
    CHECK_CLOCKS(1702, 1007, 3200);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    // Nothing old after the overlay was closed for a while
    Sleep(10 * Sec);
    console.isSlowedAnyway = false;
    CHECK(!HasFlag(OunceClkStatusFlag_CpuSlowed));
    watch();
    CHECK(!HasFlag(OunceClkStatusFlag_CpuSlowed));
    Stop();
}

TEST(TooHotForMore)
{
    Start("[0400486024DEC000]\ndocked_cpu=1702\ndocked_gpu=816\ndocked_mem=3750\n");
    console.SetApplication(Game);
    console.SetDocked(true);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 816, 3750);
    console.temperature = 760;
    Sleep(SettleNs);
    CHECK_CLOCKS(998, 816, 3200);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_Heat);
    console.temperature = 700;
    Sleep(SettleNs);
    CHECK_CLOCKS(998, 816, 3200);
    console.temperature = 640;
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 816, 3750);
    SetValue(OunceClkConfigValue_ThermalLimit, 0);
    console.temperature = 900;
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 816, 3750);
    Stop();
}

TEST(TheCpuGovernorSavesPower)
{
    Start("[values]\ncpu_governor=1\n[0400486024DEC000]\nhandheld_cpu=1305\n");
    console.SetApplication(Game);
    console.SetCoreLoad(0, 100);
    console.SetCoreLoad(6, 60);
    Sleep(4 * Sec);
    CHECK_CLOCKS(614, 561, 2133);

    console.SetCoreLoad(0, 1200);
    Sleep(300 * Ms);
    CHECK_CLOCKS(1305, 561, 2133);
    console.SetCoreLoad(0, 450);
    Sleep(4 * Sec);
    CHECK_CLOCKS(614, 561, 2133);

    int interferenceCount = 0;
    console.beforeSet = [&interferenceCount](OunceClkModule module, std::uint32_t hz)
    {
        interferenceCount += module == OunceClkModule_CPU && console.boostMode == 1 && hz < 1523200000;
    };
    for(int i = 0; i < 10; i++)
    {
        console.SetBoostMode(1);
        Sleep(SettleNs);
        CHECK_CLOCKS(1523, 306, 2133);
        console.SetBoostMode(0);
        Sleep(4 * Sec);
        CHECK_CLOCKS(614, 561, 2133);
    }
    CHECK(interferenceCount <= 4);
    console.beforeSet = nullptr;

    SetValue(OunceClkConfigValue_CpuGovernor, 0);
    Sleep(SettleNs);
    CHECK_CLOCKS(1305, 561, 2133);
    SetValue(OunceClkConfigValue_CpuGovernor, 1);
    console.SetApplication(0);
    Sleep(4 * Sec);
    CHECK_CLOCKS(614, 561, 2133);
    SetEnabled(0);
    Sleep(SettleNs);
    CHECK_SYSTEM_CLOCKS();
    SetEnabled(1);
    Sleep(4 * Sec);
    Stop();
}

TEST(TheCpuGovernorNeedsToSeeTheCores)
{
    // kaiHEN can start plugins on a single core
    console.allowedCores = 1 << 3;
    Start("[values]\ncpu_governor=1\n");
    console.SetApplication(Game);
    Sleep(10 * Sec);
    CHECK_CLOCKS(1100, 561, 2133);
    Stop();
}

TEST(CpuBoostMode)
{
    Start("[values]\ncpu_boost_mode_mhz=1702\n");
    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 561, 2133);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 306, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_None);

    console.temperature = 800;
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    CHECK_EQUAL(GetStatus().limit, OunceClkLimit_Heat);
    console.temperature = 500;
    console.isBatteryLow = true;
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    console.isBatteryLow = false;
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 306, 2133);
    SetEnabled(false);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    SetEnabled(true);

    // Not if it only lowers the GPU
    console.SetBoostMode(2);
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 306, 2133);
    console.SetBoostMode(0);
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 561, 2133);

    // The higher one counts
    SetValue(OunceClkConfigValue_CpuBoostModeMHz, 1612);
    SetClock(Game, OunceClkProfile_Handheld, OunceClkModule_CPU, 1305);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_CPU, 1702);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1612, 306, 2133);
    console.SetDocked(true);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 306, 3200);
    console.SetDocked(false);
    console.SetBoostMode(0);
    Sleep(SettleNs);
    CHECK_CLOCKS(1305, 561, 2133);

    SetValue(OunceClkConfigValue_CpuBoostModeMHz, 1523);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 2133);
    Stop();
}

TEST(AutoCpuBoost)
{
    Start("[values]\nauto_cpu_boost=1\n");
    console.SetApplication(Game);
    console.SetCoreLoad(1, UINT32_MAX);
    console.SetCoreLoad(6, 700);
    Sleep(4 * Sec);
    CHECK_CLOCKS(1100, 561, 2133);
    console.SetCoreLoad(6, UINT32_MAX);
    Sleep(500 * Ms);
    CHECK_CLOCKS(1702, 561, 2133);
    Sleep(20 * Sec);
    CHECK_CLOCKS(1702, 561, 2133);
    console.temperature = 800;
    Sleep(SettleNs);
    CHECK_CLOCKS(1100, 561, 2133);
    console.temperature = 500;
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    console.SetCoreLoad(6, 300);
    Sleep(4 * Sec);
    CHECK_CLOCKS(1100, 561, 2133);
    console.SetCoreLoad(7, UINT32_MAX);
    Sleep(500 * Ms);
    CHECK_CLOCKS(1702, 561, 2133);
    Stop();
}

TEST(TheGpuGovernorSavesPower)
{
    Start("[values]\ngpu_governor=1\n");
    console.SetApplication(Game);
    console.SetDocked(true);
    console.SetGpuLoad(200);
    Sleep(15 * Sec);
    CHECK_CLOCKS(998, 306, 3200);
    console.SetGpuLoad(950);
    Sleep(200 * Ms);
    CHECK_CLOCKS(998, 1007, 3200);
    console.SetGpuLoad(300);
    Sleep(15 * Sec);
    CHECK_CLOCKS(998, 408, 3200);
    console.SetBoostMode(1);
    Sleep(SettleNs);
    CHECK_CLOCKS(1523, 306, 3200);
    console.SetBoostMode(0);
    Sleep(SettleNs);
    SetValue(OunceClkConfigValue_GpuGovernor, 0);
    Sleep(SettleNs);
    CHECK_SYSTEM_CLOCKS();
    Stop();
}

TEST(TheFanFollowsTheCurve)
{
    constexpr std::uint64_t FollowNs = 20 * Sec;
    console.temperature = 600;
    Start();
    Sleep(5 * Sec);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
    CHECK_EQUAL(console.fanSetCount, 0);
    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Custom);
    Sleep(5 * Sec);
    CHECK_EQUAL(GetFanShare(0.45f, 30), 100);

    console.temperature = 700;
    Sleep(Sec);
    CHECK(console.GetFanLevel() > 0.45f && console.GetFanLevel() < 0.6f);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.8f, 5), 100);
    console.temperature = 685;
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.8f, 5), 100);
    for(int i = 0; i < 100; i++)
    {
        console.temperature = 690 + static_cast<std::int32_t>(Random(20));
        CHECK(std::fabs(console.GetFanLevel() - 0.8f) < 0.06f);
        Sleep(300 * Ms);
    }
    console.temperature = 500;
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.29f, 5), 100);

    OunceClkFanCurve curve = {{0, 0, 0, 0, 70, 70, 70, 70}};
    SetFanCurve(curve);
    Sleep(SettleNs);
    CHECK_EQUAL(GetFanShare(0.0f, 5), 100);
    console.temperature = 640;
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.7f, 5), 100);
    const OunceClkFanCurve newCurve = Get<OunceClkFanCurve>(OunceClkIpcCmd_GetFanCurve);
    CHECK(!std::memcmp(&curve, &newCurve, sizeof(curve)));
    CHECK(console.files[ConfigPath].content.find("60=70") != std::string::npos);
    curve.percent[2] = 101;
    CHECK(R_FAILED(Plugin::Call(OunceClkIpcCmd_SetFanCurve, &curve, sizeof(curve), nullptr, 0)));
    Stop();
    Sleep(SettleNs);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
}

TEST(EveryTitleHasItsOwnFan)
{
    constexpr std::uint64_t FollowNs = 6 * Sec;
    console.temperature = 600; // Silence: 35, Custom: 45, Performance: 60
    console.SetDocked(true);
    Start("[0400486024DEC000]\ndocked_fan=3\nhandheld_fan=1\n");
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
    CHECK_EQUAL(console.fanSetCount, 0);

    console.SetApplication(Game);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.6f, 5), 100);
    console.SetDocked(false);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.35f, 5), 100);
    console.SetCharger(true, true);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.35f, 5), 100);
    SetFanProfile(Game, OunceClkProfile_HandheldCharging, OunceClkFanProfile_Default);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
    CHECK(console.isFanControlOn);

    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Custom);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
    SetProfiles(Game, [](OunceClkTitleProfileList& profiles) { std::memset(profiles.fanProfiles, 0, sizeof(profiles.fanProfiles)); });
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.45f, 5), 100);
    CHECK(console.files[ConfigPath].content.find("_fan=") == std::string::npos);
    SetFanProfile(Game, OunceClkProfile_Handheld, OunceClkFanProfile_Performance);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.6f, 5), 100);
    CHECK(console.files[ConfigPath].content.find("[0400486024DEC000]\nhandheld_fan=3\n") != std::string::npos);
    console.SetApplication(0);
    Sleep(FollowNs);
    CHECK_EQUAL(GetFanShare(0.45f, 5), 100);
    Stop();
    Sleep(SettleNs);
    CHECK_EQUAL(GetFanShare(0.3f, 5), 100);
}

TEST(TheFanDoesNotStutter)
{
    console.temperature = 450;
    Start("[values]\nfan_profile=4\n[fan_curve]\n40=100\n45=100\n50=100\n55=100\n60=100\n65=100\n70=100\n75=100\n");
    Sleep(6 * Sec);
    const int count = console.fanSetCount;
    CHECK_EQUAL(GetFanShare(1.0f, 120), 100);
    CHECK_EQUAL(console.fanSetCount, count);

    // Something else sets the fan, or turns the system's control on again
    for(int i = 0; i < 10; i++)
    {
        console.isFanControlOn = i % 2;
        console.SetFanLevel(0.2f);
        Sleep(7 * Sec);
        CHECK(!console.isFanControlOn);
        CHECK_EQUAL(GetFanShare(1.0f, 5), 100);
    }
    Stop();
}

TEST(TheFanIsUpToTheConsoleOtherwise)
{
    console.temperature = 640;
    Start("[values]\nfan_profile=4\n[fan_curve]\n60=70\n65=70\n");
    const auto checkIsMine = [](int line)
    {
        Sleep(6 * Sec);
        const bool isMine = !console.isFanControlOn && GetFanShare(0.7f, 5) == 100;
        g_failedChecks += !isMine;
        std::fprintf(stderr, isMine ? "" : "    line %d: the fan isn't controlled\n", line);
    };
    const auto checkIsConsoles = [](int line)
    {
        Sleep(SettleNs);
        const int count = console.fanSetCount;
        const bool isConsoles = console.isFanControlOn && GetFanShare(0.3f, 10) == 100 && console.fanSetCount == count;
        g_failedChecks += !isConsoles;
        std::fprintf(stderr, isConsoles ? "" : "    line %d: the fan isn't the console's\n", line);
    };

    checkIsMine(__LINE__);
    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Default);
    checkIsConsoles(__LINE__);
    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Custom);
    checkIsMine(__LINE__);
    SetEnabled(0);
    checkIsConsoles(__LINE__);
    SetEnabled(1);
    checkIsMine(__LINE__);

    console.temperature = OUNCECLK_SENSOR_UNKNOWN;
    checkIsConsoles(__LINE__);
    console.temperature = 640;
    checkIsMine(__LINE__);

    console.cardNs = 30 * Sec;
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_CPU, 1702);
    checkIsMine(__LINE__);
    checkIsConsoles(__LINE__);
    console.cardNs = 2 * Ms;
    Sleep(15 * Sec);
    checkIsMine(__LINE__);

    console.isFanBroken = true;
    Sleep(5 * Sec);
    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Default);
    Sleep(5 * Sec);
    console.isFanBroken = false;
    checkIsConsoles(__LINE__);
    SetValue(OunceClkConfigValue_FanProfile, OunceClkFanProfile_Custom);
    checkIsMine(__LINE__);

    console.isFanControlFixed = console.isFanControlOn = true;
    Sleep(12 * Sec);
    checkIsConsoles(__LINE__);
    console.isFanControlFixed = false;
    Sleep(12 * Sec);
    checkIsMine(__LINE__);
    Stop();
}

TEST(TheFanIsQuietInSleepMode)
{
    console.temperature = 600;
    Start("[values]\nfan_profile=4\n");
    CHECK(console.hasPowerModule);
    for(int i = 0; i < 10; i++)
    {
        Sleep(5 * Sec + Random(1000) * Ms);
        CHECK(!console.isFanControlOn);
        CHECK_EQUAL(GetFanShare(0.45f, 3), 100);

        console.systemFanLevel = 0.0f;
        CHECK(console.SetPowerState(PscPmState_ReadySleep) < 100 * Ms);
        CHECK(console.isFanControlOn);
        const int count = console.fanSetCount;
        for(const PscPmState state : {PscPmState_ReadySleepCritical, PscPmState_ReadyAwakenCritical, PscPmState_ReadyAwaken, PscPmState_ReadySleep,
            PscPmState_ReadySleepCritical, PscPmState_ReadyAwakenCritical, PscPmState_ReadyAwaken})
        {
            console.systemFanLevel = Random(2) ? 0.1f : 0.0f;
            CHECK(console.SetPowerState(state) < 10 * Ms);
            Sleep(2 * Sec);
            CHECK_EQUAL(GetFanShare(console.systemFanLevel, static_cast<int>(1 + Random(20))), 100);
        }
        CHECK_EQUAL(console.fanSetCount, count);
        CHECK(console.isFanControlOn);
        CHECK(console.SetPowerState(PscPmState_Awake) < 10 * Ms);
        console.systemFanLevel = 0.3f;
        Sleep(Random(2) ? 0 : Random(300) * Ms);
        if(Random(3) == 0)
        {
            CHECK(console.SetPowerState(PscPmState_ReadySleep) < 100 * Ms);
            CHECK(console.SetPowerState(PscPmState_Awake) < 10 * Ms);
        }
    }

    CHECK_SYSTEM_CLOCKS();
    console.SetPowerState(PscPmState_ReadySleep);
    Sleep(Random(100) * Ms);
    Stop();
    CHECK(console.SetPowerState(PscPmState_Awake) < Ms);
}

TEST(TheOverlayDoesNotKeepTheConsoleAwake)
{
    Start("[values]\npoll_interval_ms=50\n");
    for(int i = 0; i < 20; i++)
    {
        for(int request = 0; request < 10; request++)
        {
            Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
            Sleep(Random(400) * Ms);
        }
        CHECK(console.hasPowerModule);
        CHECK(Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors).fanRpm != OUNCECLK_FAN_RPM_UNKNOWN);

        Sleep(Random(300) * Ms);
        CHECK(console.SetPowerState(PscPmState_ReadySleep) < 100 * Ms);
        for(int request = 0; request < 10; request++)
        {
            Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
            Sleep(Random(400) * Ms);
        }
        CHECK_EQUAL(Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors).fanRpm, OUNCECLK_FAN_RPM_UNKNOWN);
        CHECK(console.SetPowerState(PscPmState_Awake) < 10 * Ms);
        CHECK(console.isFanControlOn);
    }
    CHECK_EQUAL(console.lateFanCallCount, 0);
    Stop();
}

TEST(TheFanGoesBackWhenItsSpeedCantBeSet)
{
    console.temperature = 600;
    console.isFanSpeedBroken = true;
    Start("[values]\nfan_profile=4\n");
    Sleep(30 * Sec);
    int count = 0;
    for(int i = 0; i < 1000; i++)
    {
        Sleep(Random(100) * Ms);
        count += console.isFanControlOn;
    }
    CHECK(count >= 990);

    console.isFanSpeedBroken = false;
    Sleep(12 * Sec);
    CHECK(!console.isFanControlOn);
    CHECK_EQUAL(GetFanShare(0.45f, 3), 100);
    Stop();
    CHECK(console.isFanControlOn);
}

TEST(TheConsoleSleepsAnyway)
{
    console.temperature = 600;
    Start("[values]\nfan_profile=4\n");
    Sleep(5 * Sec);
    CHECK(!console.isFanControlOn);
    console.isFanBroken = true;
    CHECK(console.SetPowerState(PscPmState_ReadySleep) < 1500 * Ms);
    console.isFanBroken = false;
    Sleep(Sec);
    CHECK(console.isFanControlOn);
    console.wrongAnswerCount = console.lateFanCallCount = 0;
    console.SetPowerState(PscPmState_Awake);
    Stop();
}

TEST(TheFanCurveNeedsToKnowAboutTheSleepMode)
{
    console.isPowerServiceBroken = true;
    console.temperature = 600;
    Start("[values]\nfan_profile=4\n");
    CHECK(!console.hasPowerModule);
    Sleep(5 * Sec);
    CHECK(console.isFanControlOn);
    CHECK_EQUAL(GetFanShare(0.3f, 10), 100);
    CHECK_EQUAL(console.fanSetCount, 0);
    Stop();
}

TEST(AnUnknownConfigurationIsLeftAlone)
{
    console.isConfigurationKnown = false;
    Start("[0400486024DEC000]\nhandheld_cpu=1702\n");
    CHECK_SYSTEM_CLOCKS();
    console.SetApplication(Game);
    Sleep(SettleNs);
    CHECK_CLOCKS(1702, 561, 2133);
    console.SetDocked(true);
    Sleep(5 * Sec);
    CHECK_SYSTEM_CLOCKS();
    console.SetDocked(false);
    Sleep(5 * Sec);
    CHECK_CLOCKS(1702, 561, 2133);
    Stop();
}

TEST(StoredClocksSurviveABrokenClock)
{
    console.isClockBroken[OunceClkModule_GPU] = true;
    Start("[0400486024DEC000]\ndocked_cpu=1700\ndocked_gpu=1224\n");
    SetFanProfile(Game, OunceClkProfile_Docked, OunceClkFanProfile_Silence);
    Sleep(5 * Sec);
    CHECK(console.files[ConfigPath].content.find("docked_cpu=1702\ndocked_gpu=1224\ndocked_fan=1\n") != std::string::npos);
    Stop();
}

TEST(TheGovernorsWaitForTheNewClocks)
{
    console.SetDocked(true);
    Start("[values]\npoll_interval_ms=5000\ngpu_governor=1\ncpu_governor=1\n[0400486024DEC000]\ndocked_gpu=1224\ndocked_cpu=1702\n");
    console.SetApplication(Game);
    console.SetGpuLoad(5000);
    for(int core = 0; core < 6; core++)
    {
        console.SetCoreLoad(core, 5000);
    }
    Sleep(12 * Sec);
    CHECK_EQUAL(console.GetMHz(OunceClkModule_GPU), 1224);
    CHECK_EQUAL(console.GetMHz(OunceClkModule_CPU), 1702);

    int wrongCount = 0;
    console.beforeSet = [&wrongCount](OunceClkModule module, std::uint32_t hz) { wrongCount += hz > (module == OunceClkModule_GPU ? 561000000U : 1100800000U); };
    console.SetDocked(false);
    Sleep(20 * Sec);
    console.beforeSet = nullptr;
    CHECK_EQUAL(wrongCount, 0);
    CHECK_EQUAL(console.GetMHz(OunceClkModule_GPU), 561);
    CHECK_EQUAL(console.GetMHz(OunceClkModule_CPU), 1100);
    Stop();
}

TEST(AnUnknownLoadIsNotShown)
{
    Start("");
    console.SetGpuLoad(280);
    const auto getLoad = []
    {
        OunceClkSensors sensors;
        for(int i = 0; i < 10; i++)
        {
            sensors = Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
            Sleep(300 * Ms);
        }
        return static_cast<int>(sensors.gpuLoad);
    };
    CHECK_EQUAL(getLoad(), 50);
    console.isGpuLoadBroken = true;
    CHECK_EQUAL(getLoad(), OUNCECLK_LOAD_UNKNOWN);
    console.isGpuLoadBroken = false;
    CHECK_EQUAL(getLoad(), 50);
    Stop();
}

TEST(ABusyFileIsReadLater)
{
    Start("[values]\nfan_profile=1\n");
    Sleep(5 * Sec);
    console.isFileBusy = true;
    console.files[ConfigPath] = {"[values]\nfan_profile=3\n", Now() / Sec};
    Sleep(7 * Sec);
    CHECK_EQUAL(Get<OunceClkConfigValueList>(OunceClkIpcCmd_GetConfigValues).values[OunceClkConfigValue_FanProfile], 1);
    console.isFileBusy = false;
    Sleep(4 * Sec);
    CHECK_EQUAL(Get<OunceClkConfigValueList>(OunceClkIpcCmd_GetConfigValues).values[OunceClkConfigValue_FanProfile], 3);
    Stop();
}

TEST(TheTableHasAllValues)
{
    console.SetGpuLoad(280);
    Start("[values]\ncsv_write_interval_ms=1000\n");
    Sleep(30 * Sec);
    const std::string& table = console.files["/config/Ounce-clk/context.csv"].content;
    CHECK(table.starts_with("uptime_ms,"));
    const auto lineCount = std::count(table.begin(), table.end(), '\n');
    CHECK(lineCount >= 24 && lineCount <= 31);

    const std::string row = table.substr(table.rfind('\n', table.size() - 2) + 1);
    CHECK_EQUAL(std::count(row.begin(), row.end(), ','), std::count(table.begin(), table.begin() + table.find('\n'), ','));
    CHECK(row.find(",1100800000,561000000,2133000000,1100800000,") != std::string::npos);
    CHECK(row.find(",50,") != std::string::npos);

    console.files["/config/Ounce-clk/context.csv"].content.append(9 * 1024 * 1024, 'x');
    Sleep(5 * Sec);
    CHECK(console.files["/config/Ounce-clk/context.csv"].content.size() < 0x1000);
    CHECK(console.files["/config/Ounce-clk/context.csv"].content.starts_with("uptime_ms,"));
    Stop();
}

TEST(NonsenseCommands)
{
    Start();
    u8 in[OUNCECLK_IPC_MESSAGE_SIZE];
    u8 out[OUNCECLK_IPC_MESSAGE_SIZE];
    for(int i = 0; i < 20000; i++)
    {
        for(u8& byte : in)
        {
            byte = static_cast<u8>(Random(3) ? Random(4) : Random(256));
        }
        const std::uint32_t cmd = Random(40);
        Plugin::Call(cmd, in, Random(sizeof(in) + 1), out, sizeof(out));
    }
    Sleep(SettleNs);
    Stop();
}

TEST(TheOverlayGetsTheLists)
{
    Start();
    const OunceClkIpc_Version version = Get<OunceClkIpc_Version>(OunceClkIpcCmd_GetVersion);
    CHECK_EQUAL(version.apiVersion, OUNCECLK_IPC_API_VERSION);
    CHECK(!std::strcmp(version.version, "test"));
    for(std::uint32_t module = 0; module < OunceClkModule_EnumMax; module++)
    {
        std::uint32_t lastHz = 0;
        std::uint32_t total = 1;
        for(std::uint32_t first = 0; first < total; first += OUNCECLK_IPC_FREQS_MAX)
        {
            const OunceClkIpc_GetFreqList_Args args = {module, first};
            OunceClkIpc_FreqList list;
            CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_GetFreqList, &args, sizeof(args), &list, sizeof(list)), 0);
            total = list.total;
            for(std::uint32_t i = 0; i < OUNCECLK_IPC_FREQS_MAX; i++)
            {
                CHECK(first + i < total ? list.hz[i] > lastHz : !list.hz[i]);
                lastHz = first + i < total ? list.hz[i] : lastHz;
            }
        }
        CHECK(total >= 5);
    }

    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_CPU, 1000);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_GPU, 500);
    SetClock(Game, OunceClkProfile_Docked, OunceClkModule_MEM, 4000);
    SetProfiles(Game, [](OunceClkTitleProfileList& profiles)
    {
        CHECK_EQUAL(profiles.mhzMap[OunceClkProfile_Docked][OunceClkModule_CPU], 998);
        CHECK_EQUAL(profiles.mhzMap[OunceClkProfile_Docked][OunceClkModule_GPU], 510);
        CHECK_EQUAL(profiles.mhzMap[OunceClkProfile_Docked][OunceClkModule_MEM], 3750);
        CHECK_EQUAL(profiles.mhzMap[OunceClkProfile_Handheld][OunceClkModule_GPU], 0);
        profiles = {.tid = Game};
    });

    Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
    Sleep(200 * Ms);
    const OunceClkSensors sensors = Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
    CHECK_EQUAL(sensors.temps[OunceClkThermalSensor_SOC], 400);
    CHECK_EQUAL(sensors.temps[OunceClkThermalSensor_PCB], OUNCECLK_SENSOR_UNKNOWN);
    CHECK(sensors.fanRpm > 1500 && sensors.fanRpm < 2000);
    console.SetCoreLoad(2, 550);
    console.SetGpuLoad(280);
    for(int i = 0; i < 10; i++)
    {
        Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors);
        Sleep(300 * Ms);
    }
    CHECK_EQUAL(Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors).cpuLoad[2], 50);
    CHECK_EQUAL(Get<OunceClkSensors>(OunceClkIpcCmd_GetSensors).gpuLoad, 50);
    CHECK_EQUAL(GetStatus().realCpuHz, 1100800000);
    Stop();
}

// Random events, with a look at everything in between
TEST(Chaos)
{
    Start("[values]\nfan_profile=4\n");
    constexpr std::uint32_t cpuMHz[] = {0, 409, 614, 998, 1100, 1305, 1523, 1702};
    constexpr std::uint32_t gpuMHz[] = {0, 306, 408, 561, 816, 1007, 1224, 1389};
    constexpr std::uint32_t memMHz[] = {0, 1600, 2133, 2750, 3200, 3750};
    const auto getMHz = [&](std::uint32_t module) -> std::uint32_t
    {
        return module == OunceClkModule_CPU ? cpuMHz[Random(8)] : (module == OunceClkModule_GPU ? gpuMHz[Random(8)] : memMHz[Random(6)]);
    };
    bool hasThermalLimit = true;

    constexpr std::uint32_t boostMHz[] = {1523, 1612, 1702};
    for(int round = 0; round < 40; round++)
    {
        for(std::uint32_t count = Random(12); count; count--)
        {
            const std::uint32_t module = Random(OunceClkModule_EnumMax);
            const std::uint64_t tid = Random(4) ? Game : OUNCECLK_HOME_MENU_TID;
            switch(Random(21))
            {
                case 0: console.SetDocked(Random(2)); break;
                case 1: if(!console.isDocked) console.SetCharger(Random(3), Random(2)); break;
                case 2: console.SetApplication(Random(3) ? Game : 0); break;
                case 3: console.SetBoostMode(static_cast<int>(Random(3))); break;
                case 4: console.temperature = static_cast<std::int32_t>(300 + Random(600)); break;
                case 5: console.isBatteryLow = !Random(4); break;
                case 6: SetClock(tid, static_cast<OunceClkProfile>(Random(OunceClkProfile_EnumMax)), static_cast<OunceClkModule>(module),
                    static_cast<std::uint16_t>(getMHz(module))); break;
                case 7: SetOverride(static_cast<OunceClkModule>(module), Random(3) ? 0 : getMHz(module)); break;
                case 8: SetValue(OunceClkConfigValue_CpuGovernor, Random(2)); break;
                case 9: SetValue(OunceClkConfigValue_GpuGovernor, Random(2)); break;
                case 10: SetValue(OunceClkConfigValue_AutoCpuBoost, Random(2)); break;
                case 11: console.isSlowedAnyway = Random(2); break;
                case 12: console.SetGpuLoad(Random(1500)); break;
                case 13: console.SetCoreLoad(static_cast<int>(Random(8)), Random(2000)); break;
                case 14: hasThermalLimit = Random(3); SetValue(OunceClkConfigValue_ThermalLimit, hasThermalLimit ? 75 : 0); break;
                case 15: SetValue(OunceClkConfigValue_FanProfile, 1 + Random(OunceClkFanProfile_Custom)); break;
                case 16: SetFanProfile(tid, static_cast<OunceClkProfile>(Random(OunceClkProfile_EnumMax)), Random(OunceClkFanProfile_EnumMax)); break;
                case 17: console.isFanControlOn = true; break;
                case 18: console.systemFanLevel = static_cast<float>(Random(100)) / 100.0f; break;
                case 19: CHECK(console.SetPowerState(static_cast<PscPmState>(Random(2) ? 0 : Random(5))) < 100 * Ms); break;
                case 20: SetValue(OunceClkConfigValue_CpuBoostModeMHz, boostMHz[Random(3)]); break;
            }
            Sleep(Random(Random(3) ? 50 : 1000) * Ms);
        }
        if(!Random(5))
        {
            SetEnabled(Random(2));
        }
        Sleep(6 * Sec);

        const OunceClkStatus status = GetStatus();
        const std::uint32_t cpu = console.GetMHz(OunceClkModule_CPU);
        const std::uint32_t gpu = console.GetMHz(OunceClkModule_GPU);
        const std::uint32_t mem = console.GetMHz(OunceClkModule_MEM);
        const OunceClkConfigValueList values = Get<OunceClkConfigValueList>(OunceClkIpcCmd_GetConfigValues);
        const bool isStrong = console.isDocked || console.isEnough;
        CHECK_EQUAL(status.freqs[OunceClkModule_MEM] / 1000000, mem);
        if(!(status.flags & OunceClkStatusFlag_Enabled))
        {
            CHECK_SYSTEM_CLOCKS();
        }
        if(!console.isDocked && !console.isCharging)
        {
            CHECK(gpu <= 561 && mem <= 2133);
            CHECK_EQUAL(console.GetRealCpuHz(), console.hz[OunceClkModule_CPU]);
        }
        if((hasThermalLimit && console.temperature >= 750) || (console.isBatteryLow && !isStrong))
        {
            CHECK(cpu <= (console.boostMode == 1 ? 1523U : (console.isDocked ? 998U : 1100U)));
            CHECK(gpu <= (console.isDocked ? 1007U : 561U));
            CHECK(mem <= (console.isDocked ? 3200U : 2133U));
        }
        CHECK(console.boostMode != 1 || cpu >= 1523);
        for(int m = 0; m < OunceClkModule_EnumMax; m++)
        {
            const OunceClkModule module = static_cast<OunceClkModule>(m);
            const std::uint32_t mhz = console.GetMHz(module);
            const std::uint32_t systemMHz = console.GetSystemHz(module) / 1000000;
            const std::uint32_t leastMHz = m == OunceClkModule_CPU && console.boostMode == 1 ? values.values[OunceClkConfigValue_CpuBoostModeMHz] : 0;
            const std::uint32_t chosenMHz = std::max(GetChosenMHz(status, module), leastMHz);
            const bool isRaised = m == OunceClkModule_CPU && values.values[OunceClkConfigValue_AutoCpuBoost];
            const bool isLowered = (m == OunceClkModule_CPU && values.values[OunceClkConfigValue_CpuGovernor]) ||
                (m == OunceClkModule_GPU && values.values[OunceClkConfigValue_GpuGovernor]);
            const bool isUpToTheSystem = !(status.flags & OunceClkStatusFlag_Enabled) || !chosenMHz || (m == OunceClkModule_GPU && console.boostMode) ||
                (m == OunceClkModule_CPU && console.boostMode == 1 && chosenMHz < systemMHz);
            CHECK(isRaised || mhz <= (isUpToTheSystem ? systemMHz : std::max(systemMHz, chosenMHz)));
            CHECK(isRaised || isLowered || mhz == systemMHz || (!isUpToTheSystem && mhz == chosenMHz));
            CHECK(isRaised || isLowered || isUpToTheSystem || status.limit != OunceClkLimit_None || mhz == chosenMHz);
        }
        const float fanPercent = console.GetFanLevel() * 100.0f;
        const OunceClkFanProfile fanProfile = GetFanProfile(status, values);
        const OunceClkFanCurve curve = ounceclkGetFanPreset(fanProfile);
        const bool isFanControlled = status.flags & OunceClkStatusFlag_Enabled && fanProfile != OunceClkFanProfile_Default &&
            console.powerState == PscPmState_Awake;
        const float lowestPercent = static_cast<float>(FanControl::GetPercent(curve, console.temperature - 100));
        const float highestPercent = static_cast<float>(FanControl::GetPercent(curve, console.temperature + 120));
        CHECK_EQUAL(console.isFanControlOn, !isFanControlled);
        CHECK(isFanControlled ? fanPercent > lowestPercent - 1.1f && fanPercent < highestPercent + 1.1f :
            std::fabs(fanPercent - console.systemFanLevel * 100.0f) < 1.1f);
    }
    Stop();
}
