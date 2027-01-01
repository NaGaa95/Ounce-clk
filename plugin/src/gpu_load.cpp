#define NX_SERVICE_ASSUME_NON_DOMAIN
#include "gpu_load.h"

namespace
{
    constexpr std::uint32_t OpenCmd = 0;
    constexpr std::uint32_t IoctlCmd = 1;
    constexpr std::uint32_t CloseCmd = 2;
    constexpr std::uint32_t InitializeCmd = 3;

    constexpr char DevicePath[] = "/dev/nvhost-ctrl-gpu";
    constexpr std::uint32_t PmuGetGpuLoad = 0x80044715U;
    constexpr std::size_t MemorySize = 0x40000;
    constexpr std::uint32_t FullLoad = 1000;
}

Result GpuLoad::Open()
{
    struct
    {
        std::uint32_t fd;
        std::uint32_t error;
    } device = {};
    const std::uint32_t memorySize = MemorySize;

    Result rc = smGetService(&this->service, "nvdrv:t");
    if(R_SUCCEEDED(rc))
    {
        rc = tmemCreate(&this->memory, MemorySize, Perm_None);
    }
    if(R_SUCCEEDED(rc))
    {
        rc = serviceDispatchInOut(&this->service, InitializeCmd, memorySize, device.error,
            .in_num_handles = 2,
            .in_handles = {CUR_PROCESS_HANDLE, this->memory.handle},
        );
    }
    if(R_SUCCEEDED(rc) && !device.error)
    {
        rc = serviceDispatchOut(&this->service, OpenCmd, device,
            .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_In},
            .buffers = {{DevicePath, sizeof(DevicePath) - 1}},
        );
    }

    this->fd = device.fd;
    this->isOpen = R_SUCCEEDED(rc) && !device.error;
    if(!this->isOpen)
    {
        this->Release();
    }
    return R_FAILED(rc) || this->isOpen ? rc : MAKERESULT(Module_LibnxNvidia, device.error);
}

void GpuLoad::Close()
{
    if(this->isOpen)
    {
        this->isOpen = false;
        std::uint32_t error = 0;
        serviceDispatchInOut(&this->service, CloseCmd, this->fd, error);
        this->Release();
    }
}

void GpuLoad::Release()
{
    serviceClose(&this->service);
    // Not freed, the driver gives it back later
    tmemCloseHandle(&this->memory);
}

bool GpuLoad::Get(std::uint32_t* out)
{
    const std::uint32_t request[] = {this->fd, PmuGetGpuLoad};
    std::uint32_t error = 0;
    return this->isOpen &&
        R_SUCCEEDED(serviceDispatchInOut(&this->service, IoctlCmd, request, error,
            .buffer_attrs = {SfBufferAttr_HipcAutoSelect | SfBufferAttr_In, SfBufferAttr_HipcAutoSelect | SfBufferAttr_Out},
            .buffers = {{nullptr, 0}, {out, sizeof(*out)}},
        )) &&
        !error && *out <= FullLoad;
}
