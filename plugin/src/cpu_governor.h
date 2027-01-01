/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#pragma once

#include <cstdint>
#include <ounceclk.h>
#include "clock_chooser.h"
#include "freq_table.h"

class CpuGovernor
{
  public:
    static constexpr int CoreCount = OUNCECLK_CORE_COUNT;
    static constexpr std::uint64_t SampleIntervalNs = 10000000ULL;

    struct Range
    {
        std::uint32_t minHz;
        std::uint32_t normalHz;
        std::uint32_t maxHz;

        bool operator==(const Range& other) const = default;
    };

    CpuGovernor();

    void Restart();

    void AddSample(const std::uint64_t* elapsedNs, const std::uint64_t* idleNs, std::uint32_t hz);

    std::uint32_t GetTargetHz(std::uint32_t currentHz, const Range& range, const FreqTable& freqs);

    // Percent
    std::uint8_t GetLoad(int core) const;

  private:
    static constexpr int HistorySize = 100; // One second
    static constexpr int WindowSize = 20;
    static constexpr int FrameSize = 5; // Three frames at 60 FPS

    struct CoreSample
    {
        std::uint64_t elapsed;
        std::uint64_t busy;
        std::uint64_t cycles;
    };

    CoreSample GetTotal(int core, int count) const;
    void UpdateBoost(const Range& range);

    CoreSample samples[CoreCount][WindowSize];
    std::uint32_t peakHz[FrameSize];
    std::uint32_t systemUsedHz[HistorySize];
    ClockChooser chooser{HistorySize, 10};
    int samplePosition;
    int position;
    int sampleCount;
    bool isBoosted;
};
