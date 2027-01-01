#pragma once

#include <cstdint>
#include <switch.h>

inline std::uint64_t GetNs()
{
    return armTicksToNs(armGetSystemTick());
}
