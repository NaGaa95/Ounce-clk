#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "clock_channel.h"
#include "config.h"
#include "console.h"
#include "cpu_governor.h"
#include "fan_control.h"
#include "freq_table.h"
#include "gpu_governor.h"
#include "policy.h"
#include "service_guard.h"
#include "test.h"

namespace
{
    constexpr std::uint64_t Game = 0x0400486024DEC000ULL;

    FreqTable GetTable(OunceClkModule module, std::uint32_t minHz, std::uint32_t maxHz)
    {
        FreqTable table;
        table.Fill(module, minHz, maxHz);
        return table;
    }

    const FreqTable& GetCpuTable()
    {
        static const FreqTable table = GetTable(OunceClkModule_CPU, 115200000, 1702400000);
        return table;
    }

    const FreqTable& GetGpuTable()
    {
        static const FreqTable table = GetTable(OunceClkModule_GPU, 306000000, 1389750000);
        return table;
    }

    void Parse(Config& config, const char* text)
    {
        config.Parse(text, std::strlen(text));
    }
}

TEST(FreqTableHasExactClocks)
{
    for(std::uint32_t i = 0; i < GetCpuTable().count; i++)
    {
        CHECK_EQUAL(GetCpuTable().list[i] % 12800000, 0);
        CHECK(!i || GetCpuTable().list[i] > GetCpuTable().list[i - 1]);
    }
    for(std::uint32_t i = 0; i < GetGpuTable().count; i++)
    {
        CHECK_EQUAL(GetGpuTable().list[i] % 12750000, 0);
        CHECK(!i || GetGpuTable().list[i] > GetGpuTable().list[i - 1]);
    }
    CHECK_EQUAL(GetCpuTable().GetHighestHz(), 1702400000);
    CHECK_EQUAL(GetGpuTable().GetHighestHz(), 1389750000);

    for(const std::uint32_t id : {0x30000, 0x30001, 0x30002, 0x30003, 0x30004, 0x30005})
    {
        const std::uint32_t* const hz = Policy::FindConfiguration(id)->hz;
        CHECK_EQUAL(GetCpuTable().GetNearestHz(hz[OunceClkModule_CPU]), hz[OunceClkModule_CPU]);
        CHECK_EQUAL(GetGpuTable().GetNearestHz(hz[OunceClkModule_GPU]), hz[OunceClkModule_GPU]);
    }
    CHECK(!Policy::FindConfiguration(0));
    CHECK_EQUAL(Policy::GetNormalConfiguration(false).hz[OunceClkModule_GPU], OUNCECLK_BATTERY_MAX_GPU_MHZ * 1000000);
    CHECK_EQUAL(Policy::GetNormalConfiguration(false).hz[OunceClkModule_MEM], OUNCECLK_BATTERY_MAX_MEM_MHZ * 1000000);
}

TEST(NoTwoClocksAreAlmostTheSame)
{
    CHECK_EQUAL(GetCpuTable().count, 14);
    CHECK_EQUAL(GetGpuTable().count, 13);
    for(std::uint32_t i = 1; i < GetCpuTable().count; i++)
    {
        const std::uint32_t distance = GetCpuTable().list[i] - GetCpuTable().list[i - 1];
        CHECK(distance >= 76800000 && distance <= 115200000);
    }
    for(std::uint32_t i = 1; i < GetGpuTable().count; i++)
    {
        const std::uint32_t distance = GetGpuTable().list[i] - GetGpuTable().list[i - 1];
        CHECK(distance >= 51000000 && distance <= 114750000);
    }
}

TEST(FreqTableFollowsTheMemoryChips)
{
    for(const std::uint32_t maxHz : {3200000000U, 3750000000U, 4200000000U})
    {
        const FreqTable table = GetTable(OunceClkModule_MEM, 204000000, maxHz);
        CHECK_EQUAL(table.GetHighestHz(), maxHz);
        CHECK_EQUAL(table.count, maxHz == 3200000000U ? 4 : 5);
        CHECK_EQUAL(table.GetNearestHz(2133000000U), 2133000000U);
    }
}

TEST(FreqTableFindsClocks)
{
    CHECK_EQUAL(GetCpuTable().GetNearestHz(1702000000), 1702400000);
    CHECK_EQUAL(GetCpuTable().GetNearestHz(1523000000), 1523200000);
    CHECK_EQUAL(GetCpuTable().GetNearestHz(1), GetCpuTable().list[0]);
    CHECK_EQUAL(GetCpuTable().GetNearestHz(UINT32_MAX), 1702400000);
    CHECK_EQUAL(GetGpuTable().GetNearestHz(1007000000), 1007250000);
    CHECK_EQUAL(FreqTable().GetNearestHz(1007000000), 0);
    CHECK_EQUAL(GetCpuTable().GetLowestFor(998400000), 998400000);
    CHECK_EQUAL(GetCpuTable().GetLowestFor(998400001), 1100800000);
    CHECK_EQUAL(GetCpuTable().GetLowestFor(UINT64_MAX), 1702400000);
}

TEST(HeatHoldHasAMargin)
{
    HeatHold hold;
    CHECK(!hold.Update(749, 75));
    CHECK(hold.Update(750, 75));
    CHECK(hold.Update(700, 75));
    CHECK(hold.Update(OUNCECLK_SENSOR_UNKNOWN, 75));
    CHECK(!hold.Update(649, 75));
    CHECK(!hold.Update(700, 75));
    CHECK(!hold.Update(1000, 0));
}

TEST(SlowCheckNeedsAFewMeasurements)
{
    SlowCheck check;
    check.Update(550000000, 1100800000);
    check.Update(550000000, 1100800000);
    check.Update(0, 1100800000);
    CHECK(!check.IsSlow());
    check.Update(550000000, 1100800000);
    CHECK(check.IsSlow());
    check.Update(1100000000, 1100800000);
    CHECK(!check.IsSlow());

    for(int i = 0; i < 20; i++)
    {
        check.Update(i % 3 ? 550000000 : 1100000000, 1100800000);
        CHECK(!check.IsSlow());
    }
    for(int i = 0; i < 3; i++)
    {
        check.Update(550000000, 1100800000);
    }
    CHECK(check.IsSlow());
    check.Reset();
    CHECK(!check.IsSlow());
}

TEST(ConfigKeepsEverything)
{
    static Config config;
    Parse(config,
        "\xEF\xBB\xBF; a comment\r\n[values]\r\nthermal_limit_c = 80 ; another\r\nauto_cpu_boost=1\r\nfan_profile=3\r\n"
        "gpu_undervolt=3\nuncapped_clocks=1\npower_guard=0\n[gpu_voltage]\n561=500\n[fan_curve]\n40 = 10\n75=95\n"
        "[0400486024DEC000]\nhandheld_gpu=510.2\n handheld_charging_mem = 3200\nhandheld_charging_usb_gpu=816\nhandheld_fan=1\n"
        "[0400486024DEC001]\ndocked_fan=4\n");
    TextBuffer text;
    CHECK(config.Format(&text));
    // Older versions had these
    CHECK(!std::strstr(text.GetText(), "gpu_undervolt") && !std::strstr(text.GetText(), "gpu_voltage") &&
        !std::strstr(text.GetText(), "uncapped") && !std::strstr(text.GetText(), "power_guard"));

    static Config copy;
    copy.Parse(text.GetText(), text.GetSize());
    for(Config* c : {&config, &copy})
    {
        CHECK_EQUAL(c->GetValue(OunceClkConfigValue_ThermalLimit), 80);
        CHECK_EQUAL(c->GetValue(OunceClkConfigValue_AutoCpuBoost), 1);
        CHECK_EQUAL(c->GetValue(OunceClkConfigValue_CpuBoostModeMHz), 1523);
        CHECK_EQUAL(c->GetValue(OunceClkConfigValue_CpuGovernorMinMHz), 614);
        const OunceClkFanCurve curve = c->GetFanCurve();
        CHECK_EQUAL(curve.percent[0], 10);
        CHECK_EQUAL(curve.percent[1], ounceclkGetFanPreset(OunceClkFanProfile_Custom).percent[1]);
        CHECK_EQUAL(curve.percent[7], 95);
        CHECK_EQUAL(c->GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_Handheld), 510000000);
        CHECK_EQUAL(c->GetClockHz(Game, OunceClkModule_MEM, OunceClkProfile_HandheldCharging), 3200000000U);
        CHECK_EQUAL(c->GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_HandheldCharging), 510000000);
        CHECK_EQUAL(c->GetFanProfile(Game, OunceClkProfile_Handheld), OunceClkFanProfile_Silence);
        CHECK_EQUAL(c->GetFanProfile(Game, OunceClkProfile_Docked), OunceClkFanProfile_Performance);
        CHECK_EQUAL(c->GetFanProfile(Game + 1, OunceClkProfile_Docked), OunceClkFanProfile_Custom);
        CHECK(!c->TakeUnsaved());
    }

    config.SetEnabled(true);
    config.SetOverrideHz(OunceClkModule_CPU, 1);
    Parse(config, "");
    CHECK(config.IsEnabled());
    CHECK_EQUAL(config.GetOverrideHz(OunceClkModule_CPU), 1);
    CHECK_EQUAL(config.GetValue(OunceClkConfigValue_ThermalLimit), 75);
    CHECK_EQUAL(config.GetFanCurve().percent[7], ounceclkGetFanPreset(OunceClkFanProfile_Custom).percent[7]);
    OunceClkFanCurve badCurve = ounceclkGetFanPreset(OunceClkFanProfile_Custom);
    badCurve.percent[3] = 101;
    CHECK(!config.SetFanCurve(badCurve));

    OunceClkTitleProfileList profiles = {};
    profiles.tid = Game;
    CHECK(config.SetProfiles(profiles));
    CHECK(!config.TakeUnsaved());
    profiles.fanProfiles[OunceClkProfile_Docked] = OunceClkFanProfile_EnumMax;
    CHECK(!config.SetProfiles(profiles));
    profiles.fanProfiles[OunceClkProfile_Docked] = OunceClkFanProfile_Silence;
    CHECK(config.SetProfiles(profiles));
    CHECK(config.TakeUnsaved());
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_Docked), OunceClkFanProfile_Silence);
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_Handheld), OunceClkFanProfile_Default);
}

TEST(ConfigFindsTheRightClock)
{
    static Config config;
    Parse(config, "[0400486024DEC000]\nhandheld_gpu=510\nhandheld_charging_gpu=561\nhandheld_charging_official_gpu=1007\nhandheld_cpu=1203\n");
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_Handheld), 510000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_HandheldCharging), 561000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_HandheldChargingOfficial), 1007000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_Docked), 0);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_CPU, OunceClkProfile_HandheldCharging), 1203000000);
    CHECK_EQUAL(config.GetClockHz(OUNCECLK_HOME_MENU_TID, OunceClkModule_CPU, OunceClkProfile_Handheld), 0);

    Parse(config, "[values]\nfan_profile=4\n[0400486024DEC000]\nhandheld_charging_fan=1\nhandheld_charging_official_fan=3\nhandheld_fan=2\n");
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_Handheld), OunceClkFanProfile_Default);
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_HandheldCharging), OunceClkFanProfile_Silence);
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_HandheldChargingOfficial), OunceClkFanProfile_Performance);
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_Docked), OunceClkFanProfile_Custom);
    CHECK_EQUAL(config.GetFanProfile(OUNCECLK_HOME_MENU_TID, OunceClkProfile_Handheld), OunceClkFanProfile_Custom);
}

TEST(ConfigLimitsTheHandheldClocks)
{
    static Config config;
    Parse(config, "[0400486024DEC000]\nhandheld_cpu=1702\nhandheld_gpu=1007\nhandheld_mem=3200\nhandheld_charging_gpu=1007\ndocked_mem=3750\n");
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_CPU, OunceClkProfile_Handheld), 1702000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_Handheld), 561000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_MEM, OunceClkProfile_Handheld), 2133000000U);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_HandheldCharging), 1007000000);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_MEM, OunceClkProfile_HandheldCharging), 2133000000U);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_MEM, OunceClkProfile_Docked), 3750000000U);
}

TEST(ConfigSurvivesNonsense)
{
    static Config config;
    Parse(config,
        "=\n[\n[]\n[values\n]\n[values]\nthermal_limit_c=-1\nthermal_limit_c=5\npoll_interval_ms=99999999999999999999\nfoo=1\ncpu_governor=2\nfan_profile=0\nfan_profile=5\n"
        "[fan_curve]\n40=101\n42=50\n80=50\n35=50\n0=1\n=\n45=-1\n50=abc\n55=\n"
        "[xyz]\ndocked_cpu=1000\n[0400486024DEC00]\ndocked_cpu=1000\n[0400486024DEC000]\ndocked_cpu=99999\ndocked_foo=1\ndocked=1\ndock_mode=foo\n"
        "docked_gpu=\ndocked_mem=0\ndocked_fan=5\nhandheld_fan=0\nhandheld_charging_fan=x\nfan=1\nhandheld_cpu=abc");
    CHECK_EQUAL(config.GetValue(OunceClkConfigValue_ThermalLimit), 75);
    CHECK_EQUAL(config.GetValue(OunceClkConfigValue_PollingIntervalMs), 300);
    CHECK_EQUAL(config.GetValue(OunceClkConfigValue_CpuGovernor), 0);
    CHECK_EQUAL(config.GetValue(OunceClkConfigValue_FanProfile), OunceClkFanProfile_Default);
    const OunceClkFanCurve curve = config.GetFanCurve();
    const OunceClkFanCurve defaultCurve = ounceclkGetFanPreset(OunceClkFanProfile_Custom);
    CHECK(!std::memcmp(&curve, &defaultCurve, sizeof(curve)));
    TextBuffer text;
    CHECK(config.Format(&text));
    CHECK(!std::strstr(text.GetText(), "0400486024DEC"));

    for(int i = 0; i < 300; i++)
    {
        std::string random;
        for(std::uint32_t length = Simulation::Random(600); length; length--)
        {
            constexpr char characters[] = "[]=;#\n\r 0123456789abcdefdocked_cpuhandheld_charging_gpu.values\0\xEF";
            random += characters[Simulation::Random(sizeof(characters) - 1)];
        }
        config.Parse(random.data(), random.size());
        TextBuffer formatted;
        CHECK(config.Format(&formatted));
    }
}

TEST(ConfigOnlyTakesWholeNumbers)
{
    static Config config;
    Parse(config, "[0400486024DEC000]\ndocked_cpu=1,702\ndocked_gpu=1007 MHz\ndocked_mem=3200.0\ndocked_fan=2x\nhandheld_cpu=1702abc\n");
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_CPU, OunceClkProfile_Docked), 0);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_GPU, OunceClkProfile_Docked), 0);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_MEM, OunceClkProfile_Docked), 3200000000U);
    CHECK_EQUAL(config.GetFanProfile(Game, OunceClkProfile_Docked), OunceClkFanProfile_Default);
    CHECK_EQUAL(config.GetClockHz(Game, OunceClkModule_CPU, OunceClkProfile_Handheld), 0);
}

TEST(ConfigHasALimit)
{
    static Config config;
    OunceClkTitleProfileList profiles = {};
    profiles.mhzMap[OunceClkProfile_Docked][OunceClkModule_CPU] = 1702;
    for(std::size_t i = 0; i < Config::MaxTitles; i++)
    {
        profiles.tid = Game + i * 0x2000;
        CHECK(config.SetProfiles(profiles));
    }
    profiles.tid = Game + Config::MaxTitles * 0x2000;
    CHECK(!config.SetProfiles(profiles));

    OunceClkTitleProfileList empty = {};
    empty.tid = Game + 0x2000;
    CHECK(config.SetProfiles(empty));
    CHECK(config.SetProfiles(profiles));
    config.GetProfiles(Game + 0x2000, &empty);
    CHECK_EQUAL(empty.mhzMap[OunceClkProfile_Docked][OunceClkModule_CPU], 0);
    config.GetProfiles(Game + 0x4000, &empty);
    CHECK_EQUAL(empty.mhzMap[OunceClkProfile_Docked][OunceClkModule_CPU], 1702);

    CHECK(!config.SetValue(OunceClkConfigValue_EnumMax, 1));
}

// Samples of 10 ms. busyCore needs neededMHz, the others are nearly idle.
static void RunCpuGovernor(CpuGovernor* governor, const CpuGovernor::Range& range, std::uint32_t* hz, std::uint32_t neededMHz, int samples, int busyCore = 0, bool hasAllCores = true)
{
    for(int i = 0; i < samples; i++)
    {
        std::uint64_t elapsed[CpuGovernor::CoreCount];
        std::uint64_t idle[CpuGovernor::CoreCount];
        for(int core = 0; core < CpuGovernor::CoreCount; core++)
        {
            const double load = std::min(1.0, (core == busyCore ? neededMHz : 20) * 1e6 / *hz);
            elapsed[core] = core == 3 && !hasAllCores ? 0 : 10000000;
            idle[core] = static_cast<std::uint64_t>(elapsed[core] * (1.0 - load));
        }
        governor->AddSample(elapsed, idle, *hz);
        *hz = governor->GetTargetHz(*hz, range, GetCpuTable());
        CHECK(*hz >= range.minHz && *hz <= range.maxHz);
    }
}

TEST(CpuGovernorFollowsTheLoad)
{
    CpuGovernor governor;
    CpuGovernor::Range range = {614400000, 1100800000, 1100800000};
    std::uint32_t hz = 1100800000;
    const auto run = [&](std::uint32_t neededMHz, int samples, bool hasAllCores)
    {
        RunCpuGovernor(&governor, range, &hz, neededMHz, samples, 0, hasAllCores);
    };

    run(200, 40, true);
    CHECK_EQUAL(hz, 1100800000);
    run(200, 110, true);
    CHECK_EQUAL(hz, 614400000);
    run(1000, 20, true);
    CHECK_EQUAL(hz, 1100800000);
    run(500, 200, true);
    CHECK_EQUAL(hz, 716800000);
    governor.Restart();
    hz = range.normalHz;
    run(20, 300, false);
    CHECK_EQUAL(hz, 1100800000);
}

// A game at 60 FPS whose cores work one after the other. Returns the late frames.
static int RunGame(CpuGovernor* governor, std::uint32_t* hz, double seconds, double mcycles, int cores)
{
    constexpr CpuGovernor::Range range = {409600000, 1702400000, 1702400000};
    constexpr int StepsPerSample = 100;
    constexpr double StepSeconds = 0.0001;
    double busy[CpuGovernor::CoreCount] = {};
    double left = 0;
    double nextFrame = 0;
    int core = cores;
    int lateCount = 0;
    for(int step = 1; step * StepSeconds < seconds; step++)
    {
        if(step * StepSeconds >= nextFrame)
        {
            nextFrame += 1.0 / 60;
            lateCount += core < cores;
            left = core < cores ? left : mcycles / cores;
            core = core < cores ? core : 0;
        }
        if(core < cores)
        {
            busy[core] += StepSeconds;
            left -= *hz / 1e6 * StepSeconds;
            core += left <= 0;
            left = left <= 0 ? mcycles / cores : left;
        }
        if(step % StepsPerSample == 0)
        {
            std::uint64_t elapsed[CpuGovernor::CoreCount];
            std::uint64_t idle[CpuGovernor::CoreCount];
            for(int i = 0; i < CpuGovernor::CoreCount; i++)
            {
                elapsed[i] = CpuGovernor::SampleIntervalNs;
                idle[i] = elapsed[i] - std::min<std::uint64_t>(elapsed[i], std::llround(busy[i] * 1e9));
                busy[i] = 0;
            }
            governor->AddSample(elapsed, idle, *hz);
            *hz = governor->GetTargetHz(*hz, range, GetCpuTable());
        }
    }
    return lateCount;
}

TEST(CpuGovernorKeepsTheFrameRate)
{
    CpuGovernor governor;
    std::uint32_t hz = 1702400000;
    CHECK_EQUAL(RunGame(&governor, &hz, 10, 10.2, 1), 0);
    CHECK_EQUAL(hz, 819200000);
    // Twice the work: the game drops to 30 FPS and doesn't look busier
    CHECK(RunGame(&governor, &hz, 10, 20.4, 1) < 20);
    CHECK_EQUAL(hz, 1612800000);
    RunGame(&governor, &hz, 10, 10.2, 1);
    CHECK_EQUAL(hz, 819200000);

    // Three cores that are never busy at the same time
    governor.Restart();
    hz = 1702400000;
    CHECK(RunGame(&governor, &hz, 60, 15.3, 3) < 60);
    CHECK(hz >= 998400000 && hz <= 1203200000);
}

TEST(CpuBoostFollowsTheSystemCores)
{
    CpuGovernor governor;
    const CpuGovernor::Range range = {614400000, 1100800000, 1702400000};
    std::uint32_t hz = range.normalHz;
    for(int core = 0; core < CpuGovernor::CoreCount; core++)
    {
        governor.Restart();
        RunCpuGovernor(&governor, range, &hz, 5000, 500, core);
        CHECK_EQUAL(hz, core < OUNCECLK_GAME_CORE_COUNT ? range.normalHz : range.maxHz);
        RunCpuGovernor(&governor, range, &hz, 500, 200, core);
        CHECK(hz < range.normalHz);
        RunCpuGovernor(&governor, range, &hz, 950, 200, core);
        CHECK_EQUAL(hz, range.normalHz);
    }
}

TEST(CpuGovernorIgnoresShortBursts)
{
    CpuGovernor governor;
    const CpuGovernor::Range range = {409600000, 1100800000, 1100800000};
    std::uint32_t hz = 1100800000;
    RunCpuGovernor(&governor, range, &hz, 150, 200);
    CHECK_EQUAL(hz, 409600000);
    for(int i = 0; i < 10; i++)
    {
        RunCpuGovernor(&governor, range, &hz, 5000, 6, i % CpuGovernor::CoreCount);
        CHECK(hz <= 512000000);
        RunCpuGovernor(&governor, range, &hz, 150, 494);
        CHECK_EQUAL(hz, 409600000);
    }

    RunCpuGovernor(&governor, range, &hz, 5000, 25);
    CHECK_EQUAL(hz, 1100800000);
    RunCpuGovernor(&governor, range, &hz, 150, 300);
    for(int i = 0; i < 30; i++)
    {
        RunCpuGovernor(&governor, range, &hz, 5000, 2);
        RunCpuGovernor(&governor, range, &hz, 20, 1);
    }
    CHECK_EQUAL(hz, 1100800000);

    RunCpuGovernor(&governor, range, &hz, 150, 300);
    for(int i = 0; i < 100; i++)
    {
        RunCpuGovernor(&governor, range, &hz, 5000, 1, i % 3);
    }
    CHECK_EQUAL(hz, 1100800000);
}

TEST(GpuGovernorFollowsTheLoad)
{
    GpuGovernor governor;
    std::uint32_t hz = 1007250000;
    const auto run = [&](std::uint32_t neededMHz, int samples)
    {
        for(int i = 0; i < samples; i++)
        {
            for(int reading = 0; reading < 4; reading++)
            {
                governor.AddReading(std::min<std::uint32_t>(1000, neededMHz * 1000ULL / (hz / 1000000)), hz);
            }
            hz = governor.GetTargetHz(hz, 306000000, 1007250000, GetGpuTable());
            CHECK(hz >= 306000000 && hz <= 1007250000);
        }
    };
    run(100, 20);
    CHECK_EQUAL(hz, 1007250000);
    run(100, 400);
    CHECK_EQUAL(hz, 306000000);
    run(900, 5);
    CHECK_EQUAL(hz, 1007250000);
    run(400, 800);
    CHECK_EQUAL(hz, 510000000);

    // Work that takes as long at any clock
    governor.Restart();
    hz = 1007250000;
    for(int i = 0; i < 4 * 500; i++)
    {
        governor.AddReading(150, hz);
        hz = governor.GetTargetHz(hz, 306000000, 1007250000, GetGpuTable());
        CHECK(i < 4 * 50 || hz == 306000000);
    }
}

TEST(FanCurveBetweenItsPoints)
{
    const OunceClkFanCurve curve = ounceclkGetFanPreset(OunceClkFanProfile_Custom); // 0, 20, 25, 35, 45, 60, 80, 100
    CHECK_EQUAL(FanControl::GetPercent(curve, -500), 0);
    CHECK_EQUAL(FanControl::GetPercent(curve, 400), 0);
    CHECK_EQUAL(FanControl::GetPercent(curve, 449), 0);
    CHECK_EQUAL(FanControl::GetPercent(curve, 450), 20);
    CHECK_EQUAL(FanControl::GetPercent(curve, 525), 30);
    CHECK_EQUAL(FanControl::GetPercent(curve, 749), 99);
    CHECK_EQUAL(FanControl::GetPercent(curve, 750), 100);
    CHECK_EQUAL(FanControl::GetPercent(curve, 2000), 100);

    const OunceClkFanCurve strangeCurve = {{50, 100, 0, 100, 0, 0, 0, 30}};
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 0), 50);
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 475), 50);
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 500), 0);
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 575), 50);
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 749), 0);
    CHECK_EQUAL(FanControl::GetPercent(strangeCurve, 750), 30);
}

TEST(FanPresetsGoFromQuietToCool)
{
    const OunceClkFanCurve silence = ounceclkGetFanPreset(OunceClkFanProfile_Silence);
    const OunceClkFanCurve custom = ounceclkGetFanPreset(OunceClkFanProfile_Custom);
    const OunceClkFanCurve performance = ounceclkGetFanPreset(OunceClkFanProfile_Performance);
    for(int i = 0; i < OUNCECLK_FAN_POINT_COUNT; i++)
    {
        CHECK(silence.percent[i] <= custom.percent[i] && custom.percent[i] <= performance.percent[i]);
        for(const OunceClkFanCurve& curve : {silence, custom, performance})
        {
            CHECK(!i || curve.percent[i] >= curve.percent[i - 1]);
            CHECK_EQUAL(curve.percent[i] % 5, 0);
            CHECK(curve.percent[OUNCECLK_FAN_POINT_COUNT - 1] >= 80);
        }
    }
}

TEST(ServicesThatNeverAnsweredAreLeftAlone)
{
    static int callCount = 0;
    const auto open = [] { callCount++; return static_cast<Result>(0); };
    ServiceGuard::Load(1);
    CHECK_EQUAL(ServiceGuard::Open("psm", open), 0);
    CHECK_EQUAL(callCount, 1);

    // The service never answers, and the console is turned off
    static std::string content;
    ServiceGuard::Open("rgltr", []
    {
        content = Console::Get().files["/config/Ounce-clk/services.txt"].content;
        return static_cast<Result>(0);
    });
    Console::Get().files["/config/Ounce-clk/services.txt"].content = content;
    ServiceGuard::Load(1);
    CHECK_EQUAL(ServiceGuard::Open("psm", open), 0);
    CHECK_EQUAL(callCount, 2);
    CHECK(R_FAILED(ServiceGuard::Open("rgltr", open)));
    CHECK_EQUAL(callCount, 2);

    ServiceGuard::Load(1);
    CHECK(R_FAILED(ServiceGuard::Open("rgltr", open)));
    ServiceGuard::Load(2);
    CHECK_EQUAL(ServiceGuard::Open("rgltr", open), 0);
    CHECK_EQUAL(callCount, 3);
}
