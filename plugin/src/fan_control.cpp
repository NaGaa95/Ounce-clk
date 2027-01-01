#include "fan_control.h"

#include <algorithm>
#include <cmath>
#include "board.h"
#include "log.h"

namespace
{
    constexpr float SmoothingSeconds = 3.0f;
    constexpr float FallMargin = 20.0f; // Tenths of a degree
    constexpr float IntervalSeconds = FanControl::IntervalNs / 1e9f;
    constexpr float Tolerance = 0.01f;
    constexpr int UpdatesPerCheck = 4;
    constexpr int UpdatesPerRetry = 40;
}

std::uint32_t FanControl::GetPercent(const OunceClkFanCurve& curve, std::int32_t temperature)
{
    constexpr std::int32_t First = OUNCECLK_FAN_FIRST_CELSIUS * 10;
    constexpr std::int32_t Step = OUNCECLK_FAN_STEP_CELSIUS * 10;
    if(temperature < First)
    {
        return curve.percent[0];
    }

    const std::int32_t index = (temperature - First) / Step;
    if(index >= OUNCECLK_FAN_POINT_COUNT - 1)
    {
        return curve.percent[OUNCECLK_FAN_POINT_COUNT - 1];
    }

    const std::int32_t percent = curve.percent[index];
    const std::int32_t nextPercent = curve.percent[index + 1];
    // 0 is off until the next point
    return static_cast<std::uint32_t>(percent ? percent + (nextPercent - percent) * ((temperature - First) % Step) / Step : 0);
}

float FanControl::FollowTemperature(float temperature)
{
    if(!this->isHeld)
    {
        this->smoothedTemperature = this->usedTemperature = temperature;
    }
    this->smoothedTemperature += (temperature - this->smoothedTemperature) * IntervalSeconds / SmoothingSeconds;
    this->usedTemperature = std::clamp(this->usedTemperature, this->smoothedTemperature, this->smoothedTemperature + FallMargin);
    return this->usedTemperature;
}

void FanControl::Hold()
{
    bool isConsoleInCharge = true;
    float level = 0.0f;
    if(this->isHeld && Board::IsFanControlOn(&isConsoleInCharge) && !isConsoleInCharge)
    {
        this->hasFailed = false;
        if(Board::GetFanLevel(&level) && this->setLevel >= 0.0f && std::fabs(level - this->setLevel) > Tolerance)
        {
            this->setLevel = -1.0f;
        }
        return;
    }

    const bool isDone = Board::GetFanLevel(&level) && Board::SetFanControl(false) && Board::IsFanControlOn(&isConsoleInCharge) && !isConsoleInCharge;
    if(!isDone && !this->hasFailed)
    {
        Log::Line("[fan] Can't take the fan over");
    }
    this->hasFailed = !isDone;
    this->isHeld = isDone || !Board::SetFanControl(true);
    this->setLevel = -1.0f;
}

void FanControl::Update(const OunceClkFanCurve& curve, std::int32_t temperature)
{
    const float newTemperature = this->FollowTemperature(static_cast<float>(temperature));
    const bool needsCheck = ++this->updateCount >= (this->hasFailed ? UpdatesPerRetry : (this->isHeld ? UpdatesPerCheck : 0));
    if(needsCheck)
    {
        this->updateCount = 0;
        this->Hold();
    }
    if(!this->isHeld)
    {
        return;
    }

    const std::uint32_t percent = GetPercent(curve, static_cast<std::int32_t>(std::lround(newTemperature)));
    const float level = static_cast<float>(percent) / 100.0f;
    if(level == this->setLevel)
    {
        return;
    }
    if(Board::SetFanLevel(level))
    {
        this->setLevel = level;
        return;
    }

    if(!this->hasFailed)
    {
        Log::Line("[fan] Can't set the speed");
    }
    this->Release();
    this->hasFailed = true;
}

void FanControl::Release()
{
    if(this->isHeld && Board::SetFanControl(true))
    {
        this->isHeld = false;
        this->hasFailed = false;
    }
}
