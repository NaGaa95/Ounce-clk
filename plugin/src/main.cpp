/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include <switch.h>
#include <kaihen/plugin.h>
#include "board.h"
#include "clock_manager.h"
#include "config.h"
#include "ipc_service.h"
#include "log.h"
#include "now.h"
#include "restart.h"
#include "sd_card.h"
#include "service_guard.h"
#include "speedo.h"

extern "C"
{
    u32 __nx_applet_type = AppletType_None;
    // Has to be a multiple of 2 MiB
    size_t __nx_heap_size = 0x200000;

    // No services before pluginRuntimeInitializeWithService()
    void __appInit(void) {}
    void __appExit(void) {}
}

// Ultrahand reads the version from here
struct ModuleName
{
    std::uint32_t zero;
    std::uint32_t nameSize;
    alignas(4) char name[sizeof(TARGET)];
    alignas(4) char magic[4];
    std::uint32_t versionSize;
    char version[sizeof(TARGET_VERSION)];
};

__attribute__((section(".nx-module-name"), used)) extern const ModuleName g_moduleName = {
    0, sizeof(TARGET) - 1, TARGET, {'N', 'X', 'V', 'R'}, sizeof(TARGET_VERSION) - 1, TARGET_VERSION
};

namespace
{
    constexpr const char* ConfigPath = FILE_CONFIG_DIR "/config.ini";
    constexpr const char* LogFlagPath = FILE_CONFIG_DIR "/log.flag";
    constexpr std::uint64_t LogFlagIntervalNs = 5000000000ULL;
    constexpr std::size_t MaxConfigSize = 0x40000;
    constexpr std::uint64_t ConfigCheckIntervalNs = 2000000000ULL;
    constexpr std::uint64_t ConfigSaveDelayNs = 1000000000ULL;
    constexpr std::uint64_t ConfigRetryDelayNs = 10000000000ULL;
    constexpr std::uint64_t RestartIntervalNs = 1000000000ULL;
    constexpr int MaxRestartRequests = 60;
    constexpr std::size_t MainStackSize = 0x8000;
    constexpr std::uint32_t FirstSystemVersion = MAKEHOSVERSION(20, 0, 0);

    std::uint32_t ReadSystemVersion()
    {
        SetSysFirmwareVersion firmware = {};
        Result rc = setsysInitialize();
        if(R_SUCCEEDED(rc))
        {
            rc = setsysGetFirmwareVersion(&firmware);
            setsysExit();
        }
        return R_SUCCEEDED(rc) ? MAKEHOSVERSION(firmware.major, firmware.minor, firmware.micro) : FirstSystemVersion;
    }

    class ConfigFile
    {
      public:
        explicit ConfigFile(Config* config) : config(config) {}

        bool Load()
        {
            const std::uint64_t newModifiedTime = SdCard::GetModifiedTime(ConfigPath);
            TextBuffer text;
            if(!SdCard::Read(ConfigPath, &text, MaxConfigSize))
            {
                return !newModifiedTime;
            }
            this->modifiedTime = newModifiedTime;
            this->config->Parse(text.GetText(), text.GetSize());
            return true;
        }

        void Update()
        {
            const std::uint64_t now = GetNs();
            if(this->config->TakeUnsaved())
            {
                this->saveNs = now + ConfigSaveDelayNs;
            }

            if(this->saveNs)
            {
                if(now >= this->saveNs)
                {
                    this->saveNs = this->Save() ? 0 : now + ConfigRetryDelayNs;
                }
                return;
            }

            if(now < this->nextCheckNs)
            {
                return;
            }
            this->nextCheckNs = now + ConfigCheckIntervalNs;

            const std::uint64_t newModifiedTime = SdCard::GetModifiedTime(ConfigPath);
            if(newModifiedTime && newModifiedTime != this->modifiedTime)
            {
                this->Load();
            }
        }

        bool Finish()
        {
            if(this->config->TakeUnsaved() || this->saveNs)
            {
                this->saveNs = this->Save() ? 0 : GetNs() + ConfigRetryDelayNs;
            }
            return !this->saveNs;
        }

      private:
        bool Save()
        {
            TextBuffer text;
            if(!this->config->Format(&text) || !SdCard::Write(ConfigPath, text.GetText(), text.GetSize()))
            {
                Log::Line("[cfg] Can't write %s", ConfigPath);
                return false;
            }
            this->modifiedTime = SdCard::GetModifiedTime(ConfigPath);
            return true;
        }

        Config* const config;
        std::uint64_t modifiedTime = 0;
        std::uint64_t nextCheckNs = 0;
        std::uint64_t saveNs = 0;
    };

    void WriteLog()
    {
        static std::uint64_t nextCheckNs = 0;
        const std::uint64_t now = GetNs();
        if(now >= nextCheckNs)
        {
            nextCheckNs = now + LogFlagIntervalNs;
            Log::SetEnabled(SdCard::GetModifiedTime(LogFlagPath) != 0);
        }
        Log::Flush();
    }

    class Restarter
    {
      public:
        void Start() { this->requestsLeft = MaxRestartRequests; }

        void Update()
        {
            const std::uint64_t now = GetNs();
            if(!this->requestsLeft || now < this->nextNs)
            {
                return;
            }

            this->nextNs = now + RestartIntervalNs;
            this->requestsLeft--;
            const Result rc = RequestRestart();
            if(R_FAILED(rc) && !this->requestsLeft)
            {
                Log::Line("[main] kaiHEN doesn't restart the plugin: [0x%x] %04d-%04d", rc, R_MODULE(rc), R_DESCRIPTION(rc));
            }
        }

      private:
        int requestsLeft = 0;
        std::uint64_t nextNs = 0;
    };

    void Run(Config* config, ClockManager* clockManager, IpcService* service)
    {
        ConfigFile configFile(config);
        Restarter restarter;
        const bool isLoaded = configFile.Load();
        if(!isLoaded)
        {
            Log::Line("[cfg] Can't read %s", ConfigPath);
        }
        if(isLoaded && Speedo::HasRights())
        {
            OunceClkSpeedo speedo;
            const bool isRead = Speedo::Read(&speedo);
            if(isRead)
            {
                config->SetSpeedo(speedo);
            }
            if((!isRead || configFile.Finish()) && Speedo::GiveUpRights())
            {
                restarter.Start();
            }
        }

        Board::Initialize();
        clockManager->Start();
        config->SetEnabled(true);
        WriteLog();

        while(true)
        {
            const u64 programId = pluginRunningApplication();
            clockManager->Tick(programId ? programId : OUNCECLK_HOME_MENU_TID);

            // Last, the SD card can be slow
            configFile.Update();
            restarter.Update();
            WriteLog();

            const Handle handles[] = {service->GetExitEvent(), service->GetWakeEvent()->revent};
            s32 index = -1;
            if(R_SUCCEEDED(svcWaitSynchronization(&index, handles, 2, clockManager->GetIntervalNs())))
            {
                if(index == 0)
                {
                    break;
                }
                eventClear(service->GetWakeEvent());
            }
        }

        Log::Line("[main] Stopping");
        clockManager->Stop();
        Board::Exit();
        configFile.Finish();
        Log::Flush();
    }

    int Main(void*)
    {
        Handle ready = INVALID_HANDLE;
        Handle controlSession = INVALID_HANDLE;
        Result rc = pluginRuntimeInitializeWithService(&ready, &controlSession);
        if(R_FAILED(rc))
        {
            return static_cast<int>(rc);
        }

        hosversionSet(ReadSystemVersion());

        // Too large for the stack
        static Config config;
        static ClockManager clockManager(&config);
        static IpcService service(&config, &clockManager);

        rc = SdCard::Initialize();
        if(R_SUCCEEDED(rc))
        {
            SdCard::CreateDirectory("/config");
            SdCard::CreateDirectory(FILE_CONFIG_DIR);
            rc = service.Start(controlSession);
        }

        if(R_SUCCEEDED(rc))
        {
            Log::Line("[main] " TARGET " " TARGET_VERSION);
            ServiceGuard::Load(hosversionGet());

            // kaiHEN only waits a few seconds
            svcSignalEvent(ready);
            Run(&config, &clockManager, &service);
            service.Stop();
        }

        SdCard::Exit();
        pluginRuntimeExit();
        return static_cast<int>(rc);
    }
}

int main()
{
    // kaiHEN's stack is only 8 KiB
    return pluginRunWithStack(Main, nullptr, MainStackSize);
}
