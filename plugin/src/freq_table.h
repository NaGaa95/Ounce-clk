#pragma once

#include <cstdint>
#include <ounceclk.h>

struct FreqTable
{
    std::uint32_t count = 0;
    std::uint32_t list[OUNCECLK_FREQ_LIST_MAX] = {};

    void Fill(OunceClkModule module, std::uint32_t minHz, std::uint32_t maxHz);

    std::uint32_t GetNearestHz(std::uint32_t hz) const;

    // The lowest one that's at least hz, or the highest one
    std::uint32_t GetLowestFor(std::uint64_t hz) const;

    std::uint32_t GetHighestHz() const { return this->count ? this->list[this->count - 1] : 0; }
};
