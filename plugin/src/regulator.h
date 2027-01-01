#pragma once

#include <cstdint>
#include <switch.h>

class Regulator
{
  public:
    static constexpr std::uint32_t Cpu = 0x3A000003U;
    static constexpr std::uint32_t Gpu = 0x3A000004U;
    static constexpr std::uint32_t Soc = 0x3A00000BU;
    static constexpr std::uint32_t Vdd2 = 0x3A000405U;
    static constexpr std::uint32_t Vddq = 0x3A000406U;

    static Result InitializeService();
    static void ExitService();

    Result Open(std::uint32_t deviceCode);
    void Close();

    // uV
    std::uint32_t GetVoltage();

  private:
    Service session = {};
    bool isOpen = false;
};
