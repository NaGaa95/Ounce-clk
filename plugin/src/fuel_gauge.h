#pragma once

#include <cstdint>
#include <switch.h>

// MAX17050
class FuelGauge
{
  public:
    Result Open();
    void Close();

    // mW, negative on battery
    bool GetPower(std::int32_t* outNow, std::int32_t* outAverage);

  private:
    Result ReadRegisters(std::uint8_t address, std::uint16_t* out, std::size_t count);

    I2cSession session = {};
    bool isOpen = false;
};
