#include "service_guard.h"

#include <cstdlib>
#include <cstring>
#include "log.h"
#include "sd_card.h"
#include "text_buffer.h"

namespace
{
    constexpr const char* GuardPath = FILE_CONFIG_DIR "/services.txt";
    constexpr const char* VersionKey = "system";
    constexpr std::size_t MaxFileSize = 0x1000;
    constexpr int MaxServices = 16;

    enum class State
    {
        Unknown = 0,
        Asked,
        Fine,
        Blocked,
    };

    constexpr const char* StateNames[] = {"unknown", "asked", "fine", "blocked"};

    struct Entry
    {
        char name[16];
        State state;
    };

    Entry g_services[MaxServices];
    int g_serviceCount = 0;
    std::uint32_t g_systemVersion = 0;

    Entry* Find(const char* name)
    {
        for(int i = 0; i < g_serviceCount; i++)
        {
            if(!std::strcmp(g_services[i].name, name))
            {
                return &g_services[i];
            }
        }

        if(g_serviceCount == MaxServices || std::strlen(name) >= sizeof(g_services[0].name))
        {
            return nullptr;
        }

        Entry* service = &g_services[g_serviceCount++];
        std::strcpy(service->name, name);
        service->state = State::Unknown;
        return service;
    }

    void Save()
    {
        TextBuffer text;
        text.Add("; Delete this file to try blocked services again\n");
        text.Add("%s=%u\n", VersionKey, g_systemVersion);
        for(int i = 0; i < g_serviceCount; i++)
        {
            text.Add("%s=%s\n", g_services[i].name, StateNames[static_cast<int>(g_services[i].state)]);
        }

        if(!text.HasFailed())
        {
            SdCard::Write(GuardPath, text.GetText(), text.GetSize());
        }
    }
}

void ServiceGuard::Load(std::uint32_t systemVersion)
{
    g_systemVersion = systemVersion;
    g_serviceCount = 0;

    TextBuffer text;
    if(!SdCard::Read(GuardPath, &text, MaxFileSize) || !text.GetSize())
    {
        return;
    }

    std::uint32_t savedVersion = 0;
    for(char* line = std::strtok(text.GetData(), "\r\n"); line; line = std::strtok(nullptr, "\r\n"))
    {
        char* const value = std::strrchr(line, '=');
        if(*line == ';' || !value)
        {
            continue;
        }

        *value = '\0';
        if(!std::strcmp(line, VersionKey))
        {
            savedVersion = static_cast<std::uint32_t>(std::strtoul(value + 1, nullptr, 10));
            continue;
        }

        Entry* service = Find(line);
        for(int state = 0; service && state < 4; state++)
        {
            if(!std::strcmp(value + 1, StateNames[state]))
            {
                service->state = static_cast<State>(state);
            }
        }
        if(service && service->state == State::Asked)
        {
            service->state = State::Blocked;
        }
    }

    if(savedVersion != g_systemVersion)
    {
        g_serviceCount = 0;
        return;
    }

    for(int i = 0; i < g_serviceCount; i++)
    {
        if(g_services[i].state == State::Blocked)
        {
            Log::Line("[srv] Leaving %s alone, it didn't answer before", g_services[i].name);
        }
    }
}

Result ServiceGuard::Open(const char* name, Result (*initialize)())
{
    Entry* service = Find(name);
    if(service && service->state == State::Blocked)
    {
        return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    }

    const bool isNew = service && service->state == State::Unknown;
    if(isNew)
    {
        service->state = State::Asked;
        Save();
    }

    const Result rc = initialize();

    if(isNew)
    {
        service->state = State::Fine;
        Save();
    }

    if(R_FAILED(rc))
    {
        Log::Line("[srv] %s: [0x%x] %04d-%04d", name, rc, R_MODULE(rc), R_DESCRIPTION(rc));
    }
    return rc;
}
