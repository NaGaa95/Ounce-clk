#pragma once

#include <cstdint>
#include <switch.h>

// nvInitialize() would take over the session of the running game
class GpuLoad
{
  public:
    Result Open();
    void Close();

    // Permille
    bool Get(std::uint32_t* out);

  private:
    void Release();

    Service service = {};
    TransferMemory memory = {};
    std::uint32_t fd = 0;
    bool isOpen = false;
};
