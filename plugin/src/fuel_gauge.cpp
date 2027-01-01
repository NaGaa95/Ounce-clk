#define NX_SERVICE_ASSUME_NON_DOMAIN
#include "fuel_gauge.h"

namespace
{
    constexpr std::uint32_t DeviceCode = 0x39000033U;
    constexpr std::uint32_t OpenSession2Cmd = 4;

    enum Register : std::uint8_t
    {
        Register_VCell = 0x09,
        Register_Current = 0x0A,
        Register_AverageCurrent = 0x0B,
        Register_AverageVCell = 0x19,
    };

    constexpr std::int64_t SenseResistorUohm = 5000;
    constexpr std::int64_t CurrentGain = 2;

    constexpr std::uint8_t SendCmd = 0;
    constexpr std::uint8_t ReceiveCmd = 1;
    constexpr int OptionShift = 6;

    std::int64_t GetMilliAmps(std::uint16_t value)
    {
        return static_cast<std::int16_t>(value) * 1562500LL / (SenseResistorUohm * CurrentGain) / 1000;
    }

    std::int64_t GetMilliVolts(std::uint16_t value)
    {
        return (value >> 3) * 625LL / 1000;
    }
}

Result FuelGauge::Open()
{
    Result rc = i2cInitialize();
    if(R_FAILED(rc))
    {
        return rc;
    }

    const std::uint32_t deviceCode = DeviceCode;
    rc = serviceDispatchIn(i2cGetServiceSession(), OpenSession2Cmd, deviceCode,
        .out_num_objects = 1,
        .out_objects = &this->session.s,
    );
    if(R_FAILED(rc))
    {
        i2cExit();
        return rc;
    }

    this->isOpen = true;
    return 0;
}

void FuelGauge::Close()
{
    if(this->isOpen)
    {
        this->isOpen = false;
        i2csessionClose(&this->session);
        i2cExit();
    }
}

Result FuelGauge::ReadRegisters(std::uint8_t address, std::uint16_t* out, std::size_t count)
{
    const std::uint8_t size = static_cast<std::uint8_t>(count * sizeof(*out));
    const std::uint8_t commands[] = {
        SendCmd | (I2cTransactionOption_Start << OptionShift),
        1,
        address,
        ReceiveCmd | (I2cTransactionOption_All << OptionShift),
        size,
    };
    return i2csessionExecuteCommandList(&this->session, out, size, commands, sizeof(commands));
}

bool FuelGauge::GetPower(std::int32_t* outNow, std::int32_t* outAverage)
{
    static_assert(Register_Current == Register_VCell + 1 && Register_AverageCurrent == Register_VCell + 2);

    std::uint16_t values[3] = {};
    std::uint16_t averageVCell = 0;
    if(!this->isOpen || R_FAILED(this->ReadRegisters(Register_VCell, values, 3)) ||
       R_FAILED(this->ReadRegisters(Register_AverageVCell, &averageVCell, 1)))
    {
        return false;
    }

    *outNow = static_cast<std::int32_t>(GetMilliAmps(values[1]) * GetMilliVolts(values[0]) / 1000);
    *outAverage = static_cast<std::int32_t>(GetMilliAmps(values[2]) * GetMilliVolts(averageVCell) / 1000);
    return true;
}
