#include "gpu_governor.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace
{
    constexpr std::uint32_t LoadUnits = 1000U;
    constexpr std::uint32_t FullLoad = 920U;
}

GpuGovernor::GpuGovernor()
{
    this->Restart();
}

void GpuGovernor::Restart()
{
    std::fill_n(this->loads, WindowSize, 0U);
    this->sampleCount = 0;
    this->readingTotal = 0;
    this->readingCount = 0;
    this->fullCount = 0;
    this->chooser.Restart();
}

std::uint32_t GpuGovernor::GetAverage(int samples) const
{
    const int count = std::min(this->sampleCount, samples);
    return std::accumulate(this->loads + WindowSize - count, this->loads + WindowSize, 0U) / static_cast<std::uint32_t>(count);
}

void GpuGovernor::AddReading(std::uint32_t reading, std::uint32_t hz)
{
    this->readingTotal += reading;
    this->fullCount += reading >= FullLoad;
    if(++this->readingCount < ReadingCount)
    {
        return;
    }
    const std::uint32_t load = this->readingTotal / ReadingCount;
    this->readingTotal = 0;
    this->readingCount = 0;
    const bool isFull = std::exchange(this->fullCount, 0) >= ReadingCount - 1;

    std::rotate(this->loads, this->loads + 1, this->loads + WindowSize);
    this->loads[WindowSize - 1] = load;
    this->sampleCount = std::min(this->sampleCount + 1, WindowSize);
    const std::uint32_t usedHz = static_cast<std::uint32_t>(static_cast<std::uint64_t>(hz) * this->GetAverage(FrameSize) / LoadUnits);
    this->chooser.AddSample(usedHz, usedHz + usedHz / 5, isFull);
}

std::uint32_t GpuGovernor::GetTargetHz(std::uint32_t currentHz, std::uint32_t minHz, std::uint32_t maxHz, const FreqTable& freqs)
{
    return this->chooser.GetTargetHz(currentHz, minHz, maxHz, freqs);
}

std::uint8_t GpuGovernor::GetLoad() const
{
    return this->sampleCount ? static_cast<std::uint8_t>((this->GetAverage(WindowSize) + 5) / 10) : OUNCECLK_LOAD_UNKNOWN;
}
