#pragma once

#include <cstdint>
#include <switch.h>
#include <ounceclk.h>
#include "freq_table.h"
#include "lock.h"

// Remembers what to give back, a clock stays set without the plugin
class ClockChannel
{
  public:
    explicit ClockChannel(OunceClkModule module) : module(module) {}

    Result Open();
    void Close();
    bool IsOpen() const { return this->isOpen; }

    const FreqTable& GetFreqs() const { return this->freqs; }

    // For everything below
    LockableMutex mutex;

    std::uint32_t GetHz();
    void Hold(std::uint32_t hz);
    void Release(std::uint32_t stockHz);
    bool IsHeld() const { return this->isHeld; }
    std::uint32_t GetHeldHz() const { return this->isHeld ? this->requestedHz : 0; }
    bool HasLost(std::uint32_t currentHz);
    std::uint32_t GetSystemHz();

  private:
    bool Set(std::uint32_t hz);

    const OunceClkModule module;
    ClkrstSession session = {};
    FreqTable freqs;
    bool isOpen = false;
    bool isHeld = false;
    std::uint32_t requestedHz = 0;
    std::uint32_t appliedHz = 0;
    std::uint32_t systemHz = 0;
    std::uint32_t failedHz = 0;
    int inexactCount = 0;
};
