#include "log.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include "lock.h"
#include "now.h"
#include "sd_card.h"

namespace
{
    constexpr const char* LogPath = FILE_CONFIG_DIR "/log.txt";
    constexpr std::int64_t MaxFileSize = 512 * 1024;

    LockableMutex g_mutex;
    char g_lines[0x4000];
    std::size_t g_size = 0;
    std::uint32_t g_lostCount = 0;
    bool g_isEnabled = false;
}

void Log::Line(const char* format, ...)
{
    char line[256];
    const std::uint64_t ms = GetNs() / 1000000ULL;
    int length = std::snprintf(line, sizeof(line), "[%6lu.%03lu] ", ms / 1000, ms % 1000);

    va_list args;
    va_start(args, format);
    const int textLength = std::vsnprintf(line + length, sizeof(line) - 1 - length, format, args);
    va_end(args);
    length = std::min<int>(length + std::max(textLength, 0), sizeof(line) - 2);
    line[length++] = '\n';

    std::scoped_lock lock{g_mutex};
    if(g_size + length > sizeof(g_lines))
    {
        g_lostCount++;
        return;
    }
    std::copy_n(line, length, g_lines + g_size);
    g_size += length;
}

void Log::SetEnabled(bool enabled)
{
    std::scoped_lock lock{g_mutex};
    g_isEnabled = enabled;
}

void Log::Flush()
{
    static char lines[sizeof(g_lines) + 64];
    std::size_t size = 0;
    {
        std::scoped_lock lock{g_mutex};
        if(g_isEnabled)
        {
            std::copy_n(g_lines, g_size, lines);
            size = g_size;
            if(g_lostCount)
            {
                size += std::snprintf(lines + size, sizeof(lines) - size, "(%u more lines didn't fit)\n", g_lostCount);
            }
        }
        g_size = 0;
        g_lostCount = 0;
    }

    if(size)
    {
        SdCard::Append(LogPath, lines, size, MaxFileSize);
    }
}
