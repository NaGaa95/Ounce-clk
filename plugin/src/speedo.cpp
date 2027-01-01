#include "speedo.h"

#include <cstring>
#include <switch.h>
#include "log.h"
#include "sd_card.h"
#include "text_buffer.h"

namespace
{
    constexpr const char* ToolboxPath = "/kaihen/plugins/" OUNCECLK_PLUGIN_NAME "/toolbox.json";
    constexpr const char* DonorKey = "\"donor\"";
    constexpr std::size_t MaxToolboxSize = 0x400;
    constexpr u64 DonorProgramId = 0x0400000000000063ULL;

    // Reading others can crash the console
    constexpr u64 FusesAddress = 0x03810000ULL;
    constexpr u64 FusesSize = 0x1000ULL;
    constexpr std::size_t CpuSpeedoOffset = 0x114;
    constexpr std::size_t SocSpeedoOffset = 0x134;
    constexpr std::size_t SocIddqOffset = 0x140;
    constexpr std::size_t CpuIddqOffset = 0x478;
}

bool Speedo::HasRights()
{
    u64 programId = 0;
    return R_SUCCEEDED(svcGetInfo(&programId, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0)) && programId == DonorProgramId;
}

bool Speedo::Read(OunceClkSpeedo* out)
{
    u64 address = 0;
    u64 size = 0;
    const Result rc = svcQueryMemoryMapping(&address, &size, FusesAddress, FusesSize);
    if(R_FAILED(rc) || !address || size < FusesSize)
    {
        Log::Line("[spd] Can't read the fuses: 0x%x", rc);
        return false;
    }

    const auto read = [address](std::size_t offset) { return *reinterpret_cast<const volatile std::uint32_t*>(address + offset); };
    *out = {
        .cpuSpeedo = read(CpuSpeedoOffset),
        .socSpeedo = read(SocSpeedoOffset),
        .cpuIddq = read(CpuIddqOffset),
        .socIddq = read(SocIddqOffset),
    };
    return out->cpuSpeedo && out->socSpeedo;
}

bool Speedo::GiveUpRights()
{
    TextBuffer text;
    if(!SdCard::Read(ToolboxPath, &text, MaxToolboxSize))
    {
        return false;
    }

    char* const key = std::strstr(text.GetData(), DonorKey);
    if(!key)
    {
        return false;
    }

    char* line = key;
    while(line > text.GetData() && line[-1] != '\n')
    {
        line--;
    }
    const char* const next = std::strchr(key, '\n');
    const char* const rest = next ? next + 1 : key + std::strlen(key);
    const std::size_t restSize = static_cast<std::size_t>(text.GetData() + text.GetSize() - rest);
    std::memmove(line, rest, restSize);
    text.SetSize(static_cast<std::size_t>(line - text.GetData()) + restSize);

    return SdCard::Write(ToolboxPath, text.GetText(), text.GetSize());
}
