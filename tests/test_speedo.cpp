// The fuses are read once, with the rights of another program
#include <cstring>
#include <string>
#include "console.h"
#include "test.h"

namespace
{
    Console& console = Console::Get();

    constexpr std::uint64_t DonorProgramId = 0x0400000000000063ULL;
    const std::string ConfigPath = "/config/Ounce-clk/config.ini";
    const std::string ToolboxPath = "/kaihen/plugins/Ounce-clk/toolbox.json";
    const std::string Toolbox = "{\n    \"donor\": \"0400000000000063\",\n    \"requires_reboot\": false,\n    \"load_priority\": 50\n}\n";
    const std::string ToolboxAfterwards = "{\n    \"requires_reboot\": false,\n    \"load_priority\": 50\n}\n";
    const std::string Section = "\n[speedo]\ncpu=1874\nsoc=1932\ncpu_iddq=96\nsoc_iddq=412\n";

    void Start(bool hasRights, const std::string& toolbox = Toolbox)
    {
        console.fuses[0x114 / 4] = 1874;
        console.fuses[0x134 / 4] = 1932;
        console.fuses[0x140 / 4] = 412;
        console.fuses[0x478 / 4] = 96;
        console.canSeeFuses = hasRights;
        if(hasRights)
        {
            console.pluginProgramId = DonorProgramId;
        }
        console.files[ToolboxPath] = {toolbox, 1};
        Plugin::Start();
        Simulation::Sleep(2 * Simulation::Sec);
    }

    void CheckSpeedo(bool isKnown)
    {
        OunceClkSpeedo speedo;
        CHECK_EQUAL(Plugin::Call(OunceClkIpcCmd_GetSpeedo, nullptr, 0, &speedo, sizeof(speedo)), 0);
        CHECK_EQUAL(speedo.cpuSpeedo, isKnown ? 1874 : 0);
        CHECK_EQUAL(speedo.socSpeedo, isKnown ? 1932 : 0);
        CHECK_EQUAL(speedo.cpuIddq, isKnown ? 96 : 0);
        CHECK_EQUAL(speedo.socIddq, isKnown ? 412 : 0);
    }

    bool HasSaved() { return console.files[ConfigPath].content.find(Section) != std::string::npos; }
    bool HasGivenUpRights() { return console.files[ToolboxPath].content == ToolboxAfterwards; }
}

TEST(TheSpeedoIsReadOnTheFirstStart)
{
    console.files[ConfigPath] = {"[values]\nfan_profile=3\n[0400486024DEC000]\ndocked_cpu=1408\n", 1};
    console.busyRestartCount = 5;
    Start(true);
    CHECK_EQUAL(console.mappingCount, 1);
    CheckSpeedo(true);
    CHECK(HasSaved());
    CHECK(HasGivenUpRights());
    CHECK(console.files[ConfigPath].content.find("fan_profile=3") != std::string::npos);
    CHECK(console.files[ConfigPath].content.find("docked_cpu=1408") != std::string::npos);
    CHECK(Plugin::IsRunning());

    Simulation::Sleep(10 * Simulation::Sec);
    CHECK(!Plugin::IsRunning());
    CHECK_EQUAL(console.restartRequestCount, 6);
    CHECK_EQUAL(console.openSessionCount, 0);
    Plugin::Stop();
    CHECK_EQUAL(Simulation::GetThreadCount(), 1);

    console.pluginProgramId = 0x0400000000000012ULL;
    Plugin::Start();
    Simulation::Sleep(60 * Simulation::Sec);
    CheckSpeedo(true);
    CHECK(Plugin::IsRunning());
    CHECK_EQUAL(console.mappingCount, 1);
    CHECK_EQUAL(console.restartRequestCount, 6);
    Plugin::Stop();
}

TEST(TheRestartIsNotAskedForForever)
{
    console.isRestartDropped = Simulation::Random(2);
    console.busyRestartCount = console.isRestartDropped ? 0 : 1000;
    Start(true);
    Simulation::Sleep(300 * Simulation::Sec);
    CHECK_EQUAL(console.restartRequestCount, 60);
    CHECK_EQUAL(console.openSessionCount, 0);
    CHECK(Plugin::IsRunning());
    CheckSpeedo(true);
    Plugin::Stop();
}

TEST(TheSpeedoIsKnownAfterwards)
{
    console.files[ConfigPath] = {Section, 1};
    Start(false, ToolboxAfterwards);
    CheckSpeedo(true);
    CHECK_EQUAL(console.mappingCount, 0);
    CHECK_EQUAL(console.files[ConfigPath].modifiedTime, 1);

    console.files[ConfigPath] = {"[values]\nfan_profile=3\n", 99999};
    Simulation::Sleep(5 * Simulation::Sec);
    CheckSpeedo(true);
    CHECK(HasSaved());
    CHECK(console.files[ConfigPath].content.find("fan_profile=3") != std::string::npos);
    Plugin::Stop();
    CHECK(HasGivenUpRights());
}

TEST(TheSpeedoNeedsADonor)
{
    Start(false);
    CheckSpeedo(false);
    CHECK_EQUAL(console.mappingCount, 0);
    CHECK(!HasSaved());
    CHECK_EQUAL(console.restartRequestCount, 0);
    Plugin::Stop();
    CHECK(console.files[ToolboxPath].content == Toolbox);
}

TEST(TheSpeedoNeedsTheFuses)
{
    console.pluginProgramId = DonorProgramId;
    console.busyRestartCount = 1000;
    Start(false);
    CheckSpeedo(false);
    CHECK_EQUAL(console.mappingCount, 1);
    CHECK(HasGivenUpRights());
    CHECK(console.restartRequestCount > 0);
    Plugin::Stop();
    CHECK(console.files[ConfigPath].content.find("[speedo]") == std::string::npos);
}

TEST(TheRightsAreKeptUntilTheSpeedoIsSaved)
{
    console.isCardBroken = true;
    Start(true);
    CheckSpeedo(true);
    CHECK(console.files[ToolboxPath].content == Toolbox);
    console.isCardBroken = false;
    Simulation::Sleep(15 * Simulation::Sec);
    CHECK(HasSaved());
    CHECK_EQUAL(console.restartRequestCount, 0);
    Plugin::Stop();
    CHECK(console.files[ToolboxPath].content == Toolbox);
}

TEST(SettingsThatCantBeReadAreLeftAlone)
{
    const std::string settings(0x40001, ';');
    console.files[ConfigPath] = {settings, 1};
    Start(true);
    CHECK_EQUAL(console.mappingCount, 0);
    Plugin::Stop();
    CHECK(console.files[ConfigPath].content == settings);
    CHECK(console.files[ToolboxPath].content == Toolbox);
}

TEST(OtherToolboxFilesWork)
{
    const char* const files[][2] = {
        {"{\n  \"load_priority\": 50,\n  \"donor\": \"0400000000000063\"\n}", "{\n  \"load_priority\": 50,\n}"},
        {"{\"donor\": \"0400000000000063\"}", ""},
        {"{\n\"donor\": \"0400000000000063\"", "{\n"},
        {"{}\n", "{}\n"},
        {"", ""},
    };
    const auto& file = files[Simulation::Random(5)];
    console.busyRestartCount = 1000;
    Start(true, file[0]);
    CheckSpeedo(true);
    CHECK_EQUAL(console.restartRequestCount > 0, std::strcmp(file[0], file[1]) != 0);
    Plugin::Stop();
    CHECK(console.files[ToolboxPath].content == file[1]);
}
