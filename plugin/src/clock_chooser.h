#pragma once

#include <cstdint>
#include "freq_table.h"

// Finds the lowest clock that is enough for the load of the last second
class ClockChooser
{
  public:
    // lateCount: full samples in a third of a second if frames take longer than a refresh
    ClockChooser(int samplesPerSecond, int lateCount) : size(samplesPerSecond), lateCount(lateCount) {}

    void Restart();

    // usedHz: the clock that would have been enough at full load, over a few frames
    // safeHz: the same if none of the work can be done at the same time
    // isFull: no pause since the last sample
    void AddSample(std::uint32_t usedHz, std::uint32_t safeHz, bool isFull);

    std::uint32_t GetTargetHz(std::uint32_t currentHz, std::uint32_t minHz, std::uint32_t maxHz, const FreqTable& freqs);

  private:
    static constexpr int MaxSize = 100;

    enum class Test
    {
        None,
        Lower,  // Does the game still get as much done?
        Highest // Does it get more done?
    };

    struct Sample
    {
        std::uint32_t usedHz;
        std::uint32_t safeHz;
        bool isFull;
    };

    std::uint32_t GetUsedHz() const;
    int GetFullCount() const;
    std::uint64_t GetAverage(int samples, std::uint32_t Sample::* value) const;
    std::uint32_t GetLowerHz(std::uint32_t currentHz, std::uint32_t targetHz, const FreqTable& freqs);
    void Start(Test newTest, std::uint32_t currentHz, int samples);
    std::uint32_t FinishTest(std::uint32_t currentHz, const FreqTable& freqs);

    const int size;
    const int lateCount;
    Sample history[MaxSize] = {};
    int position = 0;
    int count = 0;

    Test test = Test::None;
    int testTime = 0;
    std::uint32_t lastHz = 0;       // Before the test
    std::uint64_t lastUsedHz = 0;
    std::uint64_t firstUsedHz = 0;  // Before several steps down
    int firstUsedTime = 0;

    std::uint32_t tooLowHz = 0;
    int tooLowTime = 0;
    int tooLowSeconds = 0;
    std::uint32_t noTestHz = 0;
    int noTestFullCount = 0;
    int noTestTime = 0;
    int noTestSeconds = 0;
};
