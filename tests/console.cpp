#include "console.h"

#include <algorithm>
#include <cmath>
#include <switch.h>
#include <kaihen.h>
#include <kaihen/plugin.h>
#include "board.h"
#include "sd_card.h"

using namespace Simulation;

extern int PluginMain();

namespace
{
    // kHz, by docked, boost mode and module
    constexpr std::uint32_t SystemMHz[2][3][3] = {
        {{1100800, 561000, 2133000}, {1523200, 306000, 2133000}, {1100800, 306000, 2133000}},
        {{998400, 1007250, 3200000}, {1523200, 306000, 3200000}, {998400, 306000, 3200000}},
    };

    PluginService* g_service = nullptr;
    Event g_readyEvent = {};
    Event g_exitEvent = {};
    Thread g_thread = {};
    bool g_isRunning = false;
    int (*g_main)() = nullptr;
    u32 g_version = 0;
    Event g_powerEvent = {};
}

Console& Console::Get()
{
    static Console console;
    return console;
}

Console::Console()
{
    this->lastNs = Now();
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        this->hz[m] = this->GetSystemHz(static_cast<OunceClkModule>(m));
    }
}

void Console::Advance()
{
    const std::uint64_t now = Now();
    const std::uint64_t elapsed = now - this->lastNs;
    this->lastNs = now;
    for(int core = 0; core < OUNCECLK_CORE_COUNT; core++)
    {
        const double load = std::min(1.0, this->coreMHz[core] * 1e6 / this->GetRealCpuHz());
        this->idleNs[core] += static_cast<std::uint64_t>(elapsed * (1.0 - load));
    }
}

std::uint32_t Console::GetSystemHz(OunceClkModule module) const
{
    return SystemMHz[this->isDocked][this->boostMode][module] * 1000;
}

std::uint32_t Console::GetConfigurationId() const
{
    constexpr std::uint32_t ids[2][3] = {{0x30000, 0x30002, 0x30004}, {0x30001, 0x30003, 0x30005}};
    return this->isConfigurationKnown ? ids[this->isDocked][this->boostMode] : 0x30042;
}

std::uint32_t Console::GetRealCpuHz() const
{
    const bool isPluggedIn = this->isDocked || this->isCharging;
    const bool needsMore = this->hz[OunceClkModule_GPU] > 561000000 || this->hz[OunceClkModule_MEM] >= 2750000000U;
    return this->hz[OunceClkModule_CPU] / (needsMore && (!isPluggedIn || this->isSlowedAnyway) ? 2 : 1);
}

std::uint64_t Console::GetIdleNs(int core)
{
    this->Advance();
    return this->idleNs[core];
}

void Console::SetClock(OunceClkModule module, std::uint32_t newHz)
{
    this->Advance();
    if(module == OunceClkModule_CPU)
    {
        newHz -= newHz % 12800000;
    }
    else if(module == OunceClkModule_GPU)
    {
        newHz = (newHz + 12749999) / 12750000 * 12750000;
    }
    this->hz[module] = newHz;
}

void Console::AdvanceFan()
{
    constexpr float RisePerSecond = 0.2f;
    while(this->fanNs < Now())
    {
        const std::uint64_t nextNs = std::min(Now(), this->nextFanNs);
        this->actualFanLevel = std::min(this->fanLevel, this->actualFanLevel + RisePerSecond * (nextNs - this->fanNs) / 1e9f);
        this->fanNs = nextNs;
        if(nextNs == this->nextFanNs)
        {
            this->nextFanNs += Sec - Random(50) * Ms;
            if(this->isFanControlOn)
            {
                this->fanLevel = std::round(this->systemFanLevel * 255.0f) / 255.0f;
                this->actualFanLevel = std::min(this->actualFanLevel, this->fanLevel);
            }
        }
    }
}

float Console::GetFanLevel()
{
    this->AdvanceFan();
    return this->fanLevel;
}

float Console::GetActualFanLevel()
{
    this->AdvanceFan();
    return this->actualFanLevel;
}

void Console::SetFanLevel(float level)
{
    this->AdvanceFan();
    this->fanLevel = std::round(level * 255.0f) / 255.0f;
    this->actualFanLevel = std::min(this->actualFanLevel, this->fanLevel);
}

std::uint64_t Console::SetPowerState(PscPmState state)
{
    const std::uint64_t startNs = Now();
    this->powerState = state;
    if(this->hasPowerModule)
    {
        this->isPowerStateAnswered = false;
        svcSignalEvent(g_powerEvent.wevent);
        while(this->hasPowerModule && !this->isPowerStateAnswered && Now() - startNs < 20 * Sec)
        {
            Sleep(Ms);
        }
    }
    return Now() - startNs;
}

void Console::ApplyConfiguration()
{
    Sleep(Random(20) * Ms);
    for(int m = 0; m < OunceClkModule_EnumMax; m++)
    {
        const OunceClkModule module = static_cast<OunceClkModule>(m);
        this->SetClock(module, this->GetSystemHz(module));
        Sleep(Random(500) * Us);
    }
}

void Console::SetDocked(bool newIsDocked)
{
    this->isDocked = newIsDocked;
    this->isCharging = this->isEnough = this->isOfficial = newIsDocked;
    this->ApplyConfiguration();
}

void Console::SetCharger(bool isConnected, bool isStrong)
{
    this->isCharging = isConnected;
    this->isEnough = this->isOfficial = isConnected && isStrong;
}

void Console::SetApplication(std::uint64_t programId)
{
    this->applicationId = programId;
    this->boostMode = 0;
    this->ApplyConfiguration();
}

void Console::SetBoostMode(int mode)
{
    this->boostMode = mode;
    this->ApplyConfiguration();
}

void Console::SetGpuLoad(std::uint32_t neededMHz)
{
    this->neededGpuMHz = neededMHz;
}

void Console::SetCoreLoad(int core, std::uint32_t neededMHz)
{
    this->Advance();
    this->coreMHz[core] = neededMHz;
}

Result clkrstOpenSession(ClkrstSession* session, PcvModuleId id, u32)
{
    Call();
    session->id = id;
    return 0;
}

void clkrstCloseSession(ClkrstSession* session)
{
    *session = {};
}

static OunceClkModule GetModule(const ClkrstSession* session)
{
    return static_cast<OunceClkModule>(session->id - PcvModuleId_CpuBus);
}

Result clkrstGetClockRate(ClkrstSession* session, u32* outHz)
{
    Call();
    *outHz = Console::Get().hz[GetModule(session)];
    return 0;
}

Result clkrstSetClockRate(ClkrstSession* session, u32 hz)
{
    Call();
    Console& console = Console::Get();
    const OunceClkModule module = GetModule(session);
    if(console.beforeSet)
    {
        console.beforeSet(module, hz);
    }
    console.setCounts[module]++;
    console.SetClock(module, hz);
    if(console.afterSet)
    {
        console.afterSet();
    }
    return 0;
}

Result clkrstGetPossibleClockRates(ClkrstSession* session, u32* rates, s32, PcvClockRatesListType* type, s32* outCount)
{
    if(Console::Get().isClockBroken[GetModule(session)])
    {
        return 1;
    }
    constexpr u32 ranges[][2] = {{115200000, 1702400000}, {306000000, 1389750000}, {204000000, 3750000000U}};
    std::copy_n(ranges[GetModule(session)], 2, rates);
    *type = PcvClockRatesListType_Range;
    *outCount = 2;
    return 0;
}

namespace
{
    ClockChannel g_clocks[] = {ClockChannel(OunceClkModule_CPU), ClockChannel(OunceClkModule_GPU), ClockChannel(OunceClkModule_MEM)};
}

void Board::Initialize()
{
    for(ClockChannel& clock : g_clocks)
    {
        clock.Open();
    }
}

void Board::Exit()
{
    for(ClockChannel& clock : g_clocks)
    {
        clock.Close();
    }
}

ClockChannel& Board::GetClock(OunceClkModule module)
{
    return g_clocks[module];
}

std::uint32_t Board::GetPerformanceConfiguration()
{
    Call();
    return Console::Get().GetConfigurationId();
}

bool Board::IsDocked()
{
    Call();
    return Console::Get().isDocked;
}

void Board::UpdatePower(Policy::Power* power, bool isDocked)
{
    Call();
    const Console& console = Console::Get();
    power->isDocked = isDocked;
    power->isCharging = console.isCharging;
    power->isOfficial = console.isOfficial;
    power->isEnough = console.isCharging && console.isEnough;
    power->isBatteryLow = console.isBatteryLow && !power->isEnough;
}

std::int32_t Board::GetSocTemperature()
{
    Call();
    return Console::Get().temperature;
}

std::uint32_t Board::GetRealCpuHz()
{
    Sleep(500 * Us);
    return Console::Get().GetRealCpuHz();
}

void Board::OpenGpuLoad() {}

bool Board::GetGpuLoad(std::uint32_t* out)
{
    Call();
    const Console& console = Console::Get();
    *out = std::min<std::uint64_t>(1000, console.neededGpuMHz * 1000ULL / console.GetMHz(OunceClkModule_GPU));
    return !console.isGpuLoadBroken;
}

static Console& CallFan()
{
    Call();
    Console& console = Console::Get();
    console.lateFanCallCount += console.powerState != PscPmState_Awake && console.hasPowerModule && console.isPowerStateAnswered;
    return console;
}

bool Board::GetFanLevel(float* out)
{
    Console& console = CallFan();
    *out = console.GetFanLevel();
    return !console.isFanBroken;
}

bool Board::SetFanLevel(float level)
{
    Console& console = CallFan();
    if(console.isFanBroken || console.isFanSpeedBroken)
    {
        return false;
    }
    console.SetFanLevel(level);
    console.wrongFanLevelCount += !(level >= 0.0f && level <= 1.0f);
    console.fanSetCount++;
    return true;
}

bool Board::IsFanControlOn(bool* out)
{
    Console& console = CallFan();
    *out = console.isFanControlOn;
    return !console.isFanBroken;
}

bool Board::SetFanControl(bool isOn)
{
    Console& console = CallFan();
    if(console.isFanBroken)
    {
        return false;
    }
    console.GetFanLevel();
    console.isFanControlOn = isOn || console.isFanControlFixed;
    return true;
}

void Board::ReadSensors(OunceClkSensors* out, bool canUseFanAndTc)
{
    Sleep(Random(20) * Ms);
    for(std::int16_t& temperature : out->temps)
    {
        temperature = OUNCECLK_SENSOR_UNKNOWN;
    }
    out->temps[OunceClkThermalSensor_SOC] = static_cast<std::int16_t>(Console::Get().temperature);
    out->fanRpm = canUseFanAndTc ? static_cast<std::uint16_t>(CallFan().GetActualFanLevel() * 6000.0f) : OUNCECLK_FAN_RPM_UNKNOWN;
}

Result SdCard::Initialize() { return 0; }
void SdCard::Exit() {}

bool SdCard::Read(const char* path, TextBuffer* out, std::size_t maxSize)
{
    Sleep(Console::Get().cardNs);
    const auto file = Console::Get().files.find(path);
    if(file == Console::Get().files.end() || Console::Get().isFileBusy || file->second.content.size() > maxSize || !out->Reserve(file->second.content.size()))
    {
        return false;
    }
    std::memcpy(out->GetData(), file->second.content.data(), file->second.content.size());
    out->SetSize(file->second.content.size());
    return true;
}

bool SdCard::Write(const char* path, const void* data, std::size_t size)
{
    Console& console = Console::Get();
    Sleep(console.cardNs);
    if(console.isCardBroken)
    {
        return false;
    }
    console.files[path] = {std::string(static_cast<const char*>(data), size), Now() / Sec};
    console.writeCount++;
    return true;
}

bool SdCard::Append(const char* path, const void* data, std::size_t size, std::int64_t maxSize, const char* header)
{
    Console& console = Console::Get();
    Sleep(console.cardNs);
    std::string& content = console.files[path].content;
    if(content.empty() || content.size() > static_cast<std::size_t>(maxSize))
    {
        content = header;
    }
    content.append(static_cast<const char*>(data), size);
    return true;
}

std::uint64_t SdCard::GetModifiedTime(const char* path)
{
    const auto file = Console::Get().files.find(path);
    return file == Console::Get().files.end() ? 0 : file->second.modifiedTime;
}

void SdCard::CreateDirectory(const char*) {}

Result pluginRuntimeInitializeWithService(Handle* ready, Handle* controlSession)
{
    eventCreate(&g_readyEvent, false);
    *ready = g_readyEvent.wevent;
    *controlSession = 1;
    return 0;
}

void pluginRuntimeExit() {}
int pluginRunWithStack(int (*entry)(void*), void* context, std::size_t) { return entry(context); }
u64 pluginRunningApplication() { return Console::Get().applicationId; }

Result pluginServiceStart(PluginService* service, Handle, PluginServiceHandler handler, void* context)
{
    *service = {handler, context};
    g_service = service;
    return 0;
}

Result pluginServiceAcceptExit(PluginService*, Handle* outEvent)
{
    eventCreate(&g_exitEvent, false);
    *outEvent = g_exitEvent.revent;
    return 0;
}

Result pluginServiceStop(PluginService*)
{
    g_service = nullptr;
    return 0;
}

Result svcQueryMemoryMapping(u64* address, u64* outSize, u64 physicalAddress, u64 size)
{
    Console& console = Console::Get();
    console.mappingCount++;
    if(!console.canSeeFuses || physicalAddress != 0x03810000 || size != sizeof(console.fuses))
    {
        return MAKERESULT(1, 104);
    }
    *address = reinterpret_cast<u64>(console.fuses);
    *outSize = size;
    return 0;
}

Result smGetService(Service* out, const char* name)
{
    if(std::strcmp(name, "ldr:ro"))
    {
        return 1;
    }
    Console::Get().openSessionCount++;
    *out = {1};
    return 0;
}

void serviceClose(Service* service)
{
    Console::Get().openSessionCount -= service->session != 0;
    *service = {};
}

Result kaihenAttachProcess(Service* ro) { return ro->session == 1 ? 0 : 1; }

Result kaihenOpenHomebrewSession(Service* ro, Service* out)
{
    if(ro->session != 1)
    {
        return 1;
    }
    Console::Get().openSessionCount++;
    *out = {2};
    return 0;
}

Result henRunPluginAction(Service* hen, const HenPluginName* name, HenPluginAction action)
{
    Console& console = Console::Get();
    console.restartRequestCount++;
    if(hen->session != 2 || std::strcmp(name->name, "Ounce-clk") || action != HenPluginAction_Restart)
    {
        return 1;
    }
    if(console.busyRestartCount)
    {
        console.busyRestartCount--;
        return KAIHEN_RESULT_PLUGIN_BUSY;
    }
    if(!console.isRestartDropped)
    {
        eventFire(&g_exitEvent);
    }
    return 0;
}

Result pscmInitialize()
{
    Call();
    const bool isBroken = Console::Get().isPowerServiceBroken;
    Console::Get().powerSessionCount += !isBroken;
    return isBroken ? MAKERESULT(1, 7) : 0;
}

void pscmExit()
{
    Console::Get().powerSessionCount--;
}

Result pscmGetPmModule(PscPmModule* out, PscPmModuleId id, const u32* dependencies, std::size_t dependencyCount, bool autoclear)
{
    Call();
    // Before the services for the fan go to sleep
    for(const u32 dependency : {PscPmModuleId_Fan, PscPmModuleId_Tc})
    {
        if(std::find(dependencies, dependencies + dependencyCount, dependency) == dependencies + dependencyCount)
        {
            return MAKERESULT(1, 1);
        }
    }
    eventCreate(&g_powerEvent, autoclear);
    *out = {{g_powerEvent.revent, INVALID_HANDLE, autoclear}, {1}, id};
    Console::Get().hasPowerModule = true;
    return 0;
}

Result pscPmModuleGetRequest(PscPmModule*, PscPmState* outState, u32* outFlags)
{
    Call();
    *outState = Console::Get().powerState;
    *outFlags = 0;
    return 0;
}

Result pscPmModuleAcknowledge(PscPmModule*, PscPmState state)
{
    Call();
    Console& console = Console::Get();
    console.isPowerStateAnswered = state == console.powerState;
    console.wrongAnswerCount += state != PscPmState_Awake && !console.isFanControlOn;
    return 0;
}

Result pscPmModuleFinalize(PscPmModule*)
{
    Call();
    Console::Get().hasPowerModule = false;
    return 0;
}

void pscPmModuleClose(PscPmModule* module)
{
    module->srv = {};
}

Result setsysInitialize() { return 0; }
void setsysExit() {}
Result setsysGetFirmwareVersion(SetSysFirmwareVersion* out) { *out = {22, 1, 0}; return 0; }
void hosversionSet(u32 version) { g_version = version; }
u32 hosversionGet() { return g_version; }

int Plugin::Main()
{
    return PluginMain();
}

void Plugin::Start(int (*main)())
{
    g_isRunning = true;
    g_main = main;
    threadCreate(&g_thread, [](void*) { g_main(); g_isRunning = false; }, nullptr, nullptr, 0, 0x2C, -2);
    threadStart(&g_thread);
    while(!g_readyEvent.revent || R_FAILED(eventWait(&g_readyEvent, 0)))
    {
        Sleep(Ms);
    }
}

void Plugin::Stop()
{
    if(g_exitEvent.revent)
    {
        eventFire(&g_exitEvent);
    }
    threadWaitForExit(&g_thread);
    threadClose(&g_thread);
}

bool Plugin::IsRunning()
{
    return g_isRunning;
}

Result Plugin::Call(std::uint32_t cmd, const void* in, std::size_t inSize, void* out, std::size_t outSize)
{
    Simulation::Call();
    u8 buffer[KAIHEN_PLUGIN_MESSAGE_SIZE] = {};
    std::size_t size = 0;
    const Result rc = g_service ? g_service->handler(cmd, inSize ? in : nullptr, inSize, buffer, &size, g_service->context) : 1;
    if(outSize)
    {
        std::memset(out, 0, outSize);
        std::memcpy(out, buffer, R_SUCCEEDED(rc) ? std::min(size, outSize) : 0);
    }
    return rc;
}
