/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "cpu_governor.h"
#include <algorithm>
#include <numeric>

namespace
{
    constexpr std::uint64_t FullPermille = 970ULL;
    constexpr std::uint64_t BoostPermille = 900ULL;
    constexpr std::uint64_t BoostEndPermille = 750ULL;
    constexpr int BoostSamples = 10;
}

CpuGovernor::CpuGovernor()
{
    this->Restart();
}

void CpuGovernor::Restart()
{
    std::fill_n(&this->samples[0][0], CoreCount * WindowSize, CoreSample{});
    std::fill_n(this->peakHz, FrameSize, 0U);
    std::fill_n(this->systemUsedHz, HistorySize, 0U);
    this->chooser.Restart();
    this->samplePosition = 0;
    this->position = 0;
    this->sampleCount = 0;
    this->isBoosted = false;
}

CpuGovernor::CoreSample CpuGovernor::GetTotal(int core, int count) const
{
    CoreSample total = {};
    for(int age = 1; age <= count; age++)
    {
        const CoreSample& sample = this->samples[core][(this->samplePosition + WindowSize - age) % WindowSize];
        total.elapsed += sample.elapsed;
        total.busy += sample.busy;
        total.cycles += sample.cycles;
    }
    return total;
}

void CpuGovernor::AddSample(const std::uint64_t* elapsedNs, const std::uint64_t* idleNs, std::uint32_t hz)
{
    for(int core = 0; core < CoreCount; core++)
    {
        CoreSample& sample = this->samples[core][this->samplePosition];
        sample.elapsed = elapsedNs[core];
        sample.busy = sample.elapsed - std::min(sample.elapsed, idleNs[core]);
        sample.cycles = sample.busy * hz;
    }
    this->samplePosition = (this->samplePosition + 1) % WindowSize;
    this->sampleCount = std::min(this->sampleCount + 1, WindowSize);

    // Cycles are the same at any clock, time is not
    std::uint64_t peak = 0;
    std::uint64_t gameTotalHz = 0;
    bool isFull = false;
    std::uint64_t mostSystemHz = 0;
    std::uint64_t mostSystemUsedHz = 0;
    for(int core = 0; core < CoreCount; core++)
    {
        if(core < OUNCECLK_GAME_CORE_COUNT)
        {
            // Threads wait for each other, so the busiest core of each sample counts
            const CoreSample last = this->GetTotal(core, 1);
            const std::uint64_t usedHz = last.elapsed ? last.cycles / last.elapsed : UINT32_MAX;
            peak = std::max(peak, usedHz);
            gameTotalHz += usedHz;
            isFull |= last.busy * 1000ULL >= last.elapsed * FullPermille;
        }
        else
        {
            const CoreSample total = this->GetTotal(core, WindowSize);
            mostSystemHz = std::max(mostSystemHz, total.elapsed ? total.cycles / total.elapsed : 0);

            const CoreSample recent = this->GetTotal(core, BoostSamples);
            mostSystemUsedHz = std::max(mostSystemUsedHz, recent.elapsed ? recent.cycles / recent.elapsed : 0);
        }
    }

    // Over whole frames, as a game waits for the next one after its work
    std::rotate(this->peakHz, this->peakHz + 1, this->peakHz + FrameSize);
    this->peakHz[FrameSize - 1] = static_cast<std::uint32_t>(peak);
    const std::uint64_t gameHz = std::accumulate(this->peakHz, this->peakHz + FrameSize, std::uint64_t{0}) / FrameSize;
    this->chooser.AddSample(
        static_cast<std::uint32_t>(std::max(gameHz, mostSystemHz)),
        static_cast<std::uint32_t>(std::min<std::uint64_t>(gameTotalHz + mostSystemHz, UINT32_MAX)),
        isFull
    );

    this->systemUsedHz[this->position] = static_cast<std::uint32_t>(mostSystemUsedHz);
    this->position = (this->position + 1) % HistorySize;
}

void CpuGovernor::UpdateBoost(const Range& range)
{
    if(range.maxHz <= range.normalHz || this->sampleCount < BoostSamples)
    {
        this->isBoosted = false;
        return;
    }

    if(!this->isBoosted)
    {
        const std::uint64_t lastHz = this->systemUsedHz[(this->position + HistorySize - 1) % HistorySize];
        this->isBoosted = lastHz * 1000ULL >= range.normalHz * BoostPermille;
        return;
    }

    const std::uint64_t peakHz = *std::max_element(this->systemUsedHz, this->systemUsedHz + HistorySize);
    this->isBoosted = peakHz * 1000ULL >= range.normalHz * BoostEndPermille;
}

std::uint32_t CpuGovernor::GetTargetHz(std::uint32_t currentHz, const Range& range, const FreqTable& freqs)
{
    this->UpdateBoost(range);
    if(this->isBoosted)
    {
        return range.maxHz;
    }

    return this->chooser.GetTargetHz(currentHz, range.minHz, range.normalHz, freqs);
}

std::uint8_t CpuGovernor::GetLoad(int core) const
{
    const CoreSample total = this->GetTotal(core, WindowSize);
    return total.elapsed ? static_cast<std::uint8_t>((total.busy * 100ULL + total.elapsed / 2) / total.elapsed) : OUNCECLK_LOAD_UNKNOWN;
}
