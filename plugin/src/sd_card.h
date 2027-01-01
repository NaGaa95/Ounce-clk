#pragma once

#include <cstddef>
#include <cstdint>
#include <switch.h>
#include "text_buffer.h"

#define FILE_CONFIG_DIR "/config/Ounce-clk"

// Main loop only
namespace SdCard
{
    Result Initialize();
    void Exit();

    bool Read(const char* path, TextBuffer* out, std::size_t maxSize);
    // Leaves the old or the new file, even without power
    bool Write(const char* path, const void* data, std::size_t size);
    // Starts a new file with the header when there is none, or when it's full
    bool Append(const char* path, const void* data, std::size_t size, std::int64_t maxSize, const char* header = "");
    // 0 if it doesn't exist
    std::uint64_t GetModifiedTime(const char* path);

    void CreateDirectory(const char* path);
}
