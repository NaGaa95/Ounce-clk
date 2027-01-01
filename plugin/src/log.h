#pragma once

// Lines stay in memory until Flush(), so no thread has to wait for the SD card
namespace Log
{
    void Line(const char* format, ...) __attribute__((format(printf, 1, 2)));

    void SetEnabled(bool enabled);
    void Flush();
}
