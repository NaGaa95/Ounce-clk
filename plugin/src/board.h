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
#include "clock_channel.h"
#include "policy.h"

// Main loop only, unless noted
class Board
{
  public:
    static void Initialize();
    static void Exit();

    static ClockChannel& GetClock(OunceClkModule module);

    // Any thread
    static std::uint32_t GetPerformanceConfiguration();
    static bool IsDocked();
    static void UpdatePower(Policy::Power* power, bool isDocked);
    // Tenths of a degree
    static std::int32_t GetSocTemperature();
    static std::uint32_t GetRealCpuHz();

    static void OpenGpuLoad();
    // Permille
    static bool GetGpuLoad(std::uint32_t* out);

    // 0 to 1. Any thread.
    static bool GetFanLevel(float* out);
    static bool SetFanLevel(float level);
    static bool IsFanControlOn(bool* out);
    static bool SetFanControl(bool isOn);

    static void ReadSensors(OunceClkSensors* out, bool canUseFanAndTc);
};
