#pragma once

#include <cstdint>
#include "clock_chooser.h"
#include "freq_table.h"

class GpuGovernor
{
  public:
    static constexpr std::uint64_t ReadIntervalNs = 5000000ULL;

    GpuGovernor();

    void Restart();

    // Permille
    void AddReading(std::uint32_t load, std::uint32_t hz);

    std::uint32_t GetTargetHz(std::uint32_t currentHz, std::uint32_t minHz, std::uint32_t maxHz, const FreqTable& freqs);

    // Percent
    std::uint8_t GetLoad() const;

  private:
    static constexpr int ReadingCount = 4; // For one sample, in case the driver only looks at a short moment
    static constexpr int WindowSize = 8;
    static constexpr int FrameSize = 5; // Three frames at 30 FPS

    std::uint32_t GetAverage(int samples) const;

    std::uint32_t readingTotal;
    int readingCount;
    int fullCount;
    std::uint32_t loads[WindowSize];
    int sampleCount;
    ClockChooser chooser{50, 3};
};
