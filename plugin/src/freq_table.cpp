#include "freq_table.h"

#include <iterator>

namespace
{
    constexpr std::uint32_t MaxDifferenceHz = 1000000U;

    constexpr std::uint32_t CpuStepHz = 12800000U;
    constexpr std::uint32_t GpuStepHz = 12750000U;

    constexpr std::uint32_t CpuFreqs[] = {
        32 * CpuStepHz,  // 409.6
        40 * CpuStepHz,  // 512
        48 * CpuStepHz,  // 614.4
        56 * CpuStepHz,  // 716.8
        64 * CpuStepHz,  // 819.2
        72 * CpuStepHz,  // 921.6
        78 * CpuStepHz,  // 998.4, docked
        86 * CpuStepHz,  // 1100.8, handheld
        94 * CpuStepHz,  // 1203.2
        102 * CpuStepHz, // 1305.6
        110 * CpuStepHz, // 1408
        119 * CpuStepHz, // 1523.2, boost mode
        126 * CpuStepHz, // 1612.8
        133 * CpuStepHz, // 1702.4
    };

    constexpr std::uint32_t GpuFreqs[] = {
        24 * GpuStepHz,  // 306, boost mode
        32 * GpuStepHz,  // 408
        40 * GpuStepHz,  // 510
        44 * GpuStepHz,  // 561, handheld
        48 * GpuStepHz,  // 612
        56 * GpuStepHz,  // 714
        64 * GpuStepHz,  // 816
        72 * GpuStepHz,  // 918
        79 * GpuStepHz,  // 1007.25, docked
        88 * GpuStepHz,  // 1122
        96 * GpuStepHz,  // 1224
        104 * GpuStepHz, // 1326
        109 * GpuStepHz, // 1389.75
    };

    // The highest one comes from the console
    constexpr std::uint32_t MemFreqs[] = {
        1600000000U,
        2133000000U, // Handheld
        2750000000U,
        3200000000U, // Docked
    };
}

void FreqTable::Fill(OunceClkModule module, std::uint32_t minHz, std::uint32_t maxHz)
{
    const std::uint32_t* freqs = nullptr;
    std::size_t freqCount = 0;
    switch(module)
    {
        case OunceClkModule_CPU:
            freqs = CpuFreqs;
            freqCount = std::size(CpuFreqs);
            break;
        case OunceClkModule_GPU:
            freqs = GpuFreqs;
            freqCount = std::size(GpuFreqs);
            break;
        case OunceClkModule_MEM:
            freqs = MemFreqs;
            freqCount = std::size(MemFreqs);
            break;
        default:
            return;
    }

    this->count = 0;
    for(std::size_t i = 0; i < freqCount; i++)
    {
        if(freqs[i] >= minHz && freqs[i] <= maxHz)
        {
            this->list[this->count++] = freqs[i];
        }
    }
    if(maxHz > this->GetHighestHz() + MaxDifferenceHz)
    {
        this->list[this->count++] = maxHz;
    }
}

std::uint32_t FreqTable::GetNearestHz(std::uint32_t hz) const
{
    std::uint32_t nearestHz = 0;
    for(std::uint32_t i = 0; i < this->count; i++)
    {
        const std::uint32_t distance = this->list[i] > hz ? this->list[i] - hz : hz - this->list[i];
        const std::uint32_t nearestDistance = nearestHz > hz ? nearestHz - hz : hz - nearestHz;
        if(!nearestHz || distance < nearestDistance)
        {
            nearestHz = this->list[i];
        }
    }
    return nearestHz;
}

std::uint32_t FreqTable::GetLowestFor(std::uint64_t hz) const
{
    for(std::uint32_t i = 0; i < this->count; i++)
    {
        if(this->list[i] >= hz)
        {
            return this->list[i];
        }
    }
    return this->GetHighestHz();
}
