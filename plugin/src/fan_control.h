#pragma once

#include <cstdint>
#include <ounceclk.h>

class FanControl
{
  public:
    static constexpr std::uint64_t IntervalNs = 250000000ULL;

    // Temperatures in tenths of a degree
    static std::uint32_t GetPercent(const OunceClkFanCurve& curve, std::int32_t temperature);

    void Update(const OunceClkFanCurve& curve, std::int32_t temperature);
    void Release();
    bool IsHeld() const { return this->isHeld; }

  private:
    float FollowTemperature(float temperature);
    void Hold();

    bool isHeld = false;
    bool hasFailed = false;
    int updateCount = 0;
    float setLevel = 0.0f;
    float smoothedTemperature = 0.0f;
    float usedTemperature = 0.0f;
};
