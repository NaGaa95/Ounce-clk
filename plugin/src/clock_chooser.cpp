#include "clock_chooser.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace
{
    // Nothing changes between the first two
    constexpr std::uint64_t TargetPermille = 800ULL;
    constexpr std::uint64_t HighPermille = 900ULL;
    constexpr std::uint64_t FullPermille = 960ULL;

    // Memory doesn't get slower with the clock, so a part of the difference is normal.
    // Lost frames make it a big one at once.
    constexpr std::uint64_t LessPermille = 850ULL;
    constexpr std::uint64_t LessInAllPermille = 650ULL;
    constexpr std::uint64_t MorePermille = 1350ULL;

    constexpr int MoreFullCount = 5;
    constexpr int FirstPauseSeconds = 10;
    constexpr int LongestPauseSeconds = 80;

    int GetNextPause(int seconds)
    {
        return std::clamp(seconds * 2, FirstPauseSeconds, LongestPauseSeconds);
    }
}

void ClockChooser::Restart()
{
    this->position = 0;
    this->count = 0;
    this->test = Test::None;
    this->firstUsedTime = 0;
    this->tooLowTime = 0;
    this->tooLowSeconds = 0;
    this->noTestTime = 0;
    this->noTestSeconds = 0;
}

void ClockChooser::AddSample(std::uint32_t usedHz, std::uint32_t safeHz, bool isFull)
{
    this->history[this->position] = {usedHz, safeHz, isFull};
    this->position = (this->position + 1) % this->size;
    this->count = std::min(this->count + 1, this->size);
    for(int* time : {&this->testTime, &this->firstUsedTime, &this->tooLowTime, &this->noTestTime})
    {
        *time = std::max(*time - 1, 0);
    }
}

std::uint32_t ClockChooser::GetUsedHz() const
{
    // Without the highest tenth: short bursts are over before a higher clock could help
    std::uint32_t sorted[MaxSize];
    std::transform(this->history, this->history + this->count, sorted, [](const Sample& sample) { return sample.usedHz; });
    std::uint32_t* const used = sorted + this->count / 10;
    std::nth_element(sorted, used, sorted + this->count, std::greater<>());
    return *used;
}

int ClockChooser::GetFullCount() const
{
    int fullCount = 0;
    for(int age = 1; age <= std::min(this->size / 3, this->count); age++)
    {
        fullCount += this->history[(this->position + this->size - age) % this->size].isFull;
    }
    return fullCount;
}

std::uint64_t ClockChooser::GetAverage(int samples, std::uint32_t Sample::* value) const
{
    samples = std::min(samples, this->count);
    std::uint64_t total = 0;
    for(int age = 1; age <= samples; age++)
    {
        total += this->history[(this->position + this->size - age) % this->size].*value;
    }
    return total / static_cast<std::uint64_t>(samples);
}

void ClockChooser::Start(Test newTest, std::uint32_t currentHz, int samples)
{
    this->test = newTest;
    this->testTime = samples;
    this->lastHz = currentHz;
    this->noTestFullCount = this->GetFullCount();
    this->lastUsedHz = this->GetAverage(this->size * 2 / 5, &Sample::usedHz);
    if(newTest == Test::Lower)
    {
        this->firstUsedHz = this->firstUsedTime ? this->firstUsedHz : this->lastUsedHz;
        this->firstUsedTime = this->size * 2;
    }
}

std::uint32_t ClockChooser::FinishTest(std::uint32_t currentHz, const FreqTable& freqs)
{
    const std::uint64_t usedHz = this->GetAverage(this->size * 2 / 5, &Sample::usedHz);
    const Test finished = std::exchange(this->test, Test::None);
    if(finished == Test::Lower)
    {
        if(usedHz * 1000ULL >= this->lastUsedHz * LessPermille && usedHz * 1000ULL >= this->firstUsedHz * LessInAllPermille)
        {
            return currentHz;
        }
        this->tooLowHz = this->lastHz; // Only just enough
        this->tooLowSeconds = GetNextPause(this->tooLowSeconds);
        this->tooLowTime = this->tooLowSeconds * this->size;
        this->count = 0;
        return freqs.GetLowestFor(this->lastHz + 1ULL);
    }

    if(usedHz * 1000ULL > this->lastUsedHz * MorePermille)
    {
        this->noTestSeconds = 0;
        this->count = std::min(this->count, this->size * 2 / 5); // What was before doesn't count
        return currentHz;
    }
    this->noTestSeconds = GetNextPause(this->noTestSeconds);
    this->noTestTime = this->noTestSeconds * this->size;
    this->noTestHz = this->lastHz;
    return this->lastHz;
}

std::uint32_t ClockChooser::GetLowerHz(std::uint32_t currentHz, std::uint32_t targetHz, const FreqTable& freqs)
{
    if(this->tooLowTime)
    {
        targetHz = std::max(targetHz, freqs.GetLowestFor(this->tooLowHz + 1ULL));
    }
    const std::uint64_t safeHz = this->GetAverage(this->size / 2, &Sample::safeHz) * 1000ULL / TargetPermille;
    const std::uint32_t lowerHz = std::max(targetHz, freqs.GetLowestFor(safeHz));
    if(lowerHz < currentHz)
    {
        this->firstUsedTime = 0;
        return lowerHz;
    }
    if(targetHz >= currentHz)
    {
        return currentHz;
    }

    // From here on it could be too low, so one step after the other
    this->Start(Test::Lower, currentHz, this->size * 3 / 5);
    std::uint32_t stepHz = targetHz;
    for(std::uint32_t i = 0; i < freqs.count && freqs.list[i] < currentHz; i++)
    {
        stepHz = std::max(stepHz, freqs.list[i]);
    }
    return stepHz;
}

std::uint32_t ClockChooser::GetTargetHz(std::uint32_t currentHz, std::uint32_t minHz, std::uint32_t maxHz, const FreqTable& freqs)
{
    if(!this->count || currentHz > maxHz)
    {
        this->test = Test::None;
        return maxHz;
    }
    if(this->test != Test::None && !this->testTime)
    {
        currentHz = std::clamp(this->FinishTest(currentHz, freqs), minHz, maxHz);
        if(!this->count)
        {
            return currentHz;
        }
    }

    // At full load nobody knows how much is missing, and a game that waits for the next refresh doesn't even show it
    const bool isFull = this->GetAverage(3, &Sample::usedHz) * 1000ULL >= currentHz * FullPermille;
    const int fullCount = this->GetFullCount();
    const bool isLate = fullCount >= this->lateCount &&
        (!this->noTestTime || currentHz < this->noTestHz || fullCount >= this->noTestFullCount + MoreFullCount);
    if(currentHz < maxHz && (isFull || isLate) && this->test != Test::Highest)
    {
        this->Start(Test::Highest, currentHz, this->size / 2);
        return maxHz;
    }

    const std::uint64_t usedHz = this->GetUsedHz();
    const std::uint32_t targetHz = std::clamp(freqs.GetLowestFor(usedHz * 1000ULL / TargetPermille), minHz, maxHz);
    if(currentHz < minHz || (usedHz * 1000ULL > currentHz * HighPermille && targetHz > currentHz))
    {
        this->test = Test::None;
        return targetHz;
    }
    if(this->count < this->size / 2 || this->test != Test::None || isFull || targetHz >= currentHz)
    {
        return currentHz;
    }

    return this->GetLowerHz(currentHz, targetHz, freqs);
}
