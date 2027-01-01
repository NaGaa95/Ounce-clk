#pragma once

#include <cstdint>
#include <switch.h>

// SM never answers for a service that doesn't exist, which hangs kaiHEN. So one that didn't answer isn't asked again.
namespace ServiceGuard
{
    void Load(std::uint32_t systemVersion);

    // Main loop only
    Result Open(const char* name, Result (*initialize)());
}
