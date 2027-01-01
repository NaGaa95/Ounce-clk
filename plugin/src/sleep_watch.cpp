#include "sleep_watch.h"

#include <iterator>
#include "log.h"
#include "service_guard.h"

namespace
{
    // Unique, the system's own are below 0x100
    constexpr PscPmModuleId ModuleId = static_cast<PscPmModuleId>(0x5343);
    constexpr std::uint32_t Dependencies[] = {PscPmModuleId_Fan, PscPmModuleId_Tc};
    constexpr std::size_t StackSize = 0x4000;
    constexpr int Priority = 0x2C;
    constexpr std::uint64_t BusyIntervalNs = 5000000ULL;
    constexpr int MaxBusyIntervals = 200;
}

bool SleepWatch::Start(Event* newChangeEvent)
{
    if(this->hasTried)
    {
        return this->isStarted;
    }
    this->hasTried = true;
    this->changeEvent = newChangeEvent;

    if(R_FAILED(ServiceGuard::Open("psc:m", pscmInitialize)))
    {
        return false;
    }

    // The system waits for the thread as soon as there's a module
    Result rc = eventCreate(&this->stopEvent, false);
    if(R_SUCCEEDED(rc))
    {
        rc = threadCreate(&this->thread, &SleepWatch::ThreadFunc, this, nullptr, StackSize, Priority, -2);
        if(R_SUCCEEDED(rc))
        {
            rc = pscmGetPmModule(&this->module, ModuleId, Dependencies, std::size(Dependencies), false);
            if(R_SUCCEEDED(rc))
            {
                rc = threadStart(&this->thread);
                if(R_SUCCEEDED(rc))
                {
                    this->isStarted = true;
                    return true;
                }
                this->CloseModule();
            }
            threadClose(&this->thread);
        }
        eventClose(&this->stopEvent);
    }
    pscmExit();
    Log::Line("[slp] Can't watch for the sleep mode: [0x%x] %04d-%04d", rc, R_MODULE(rc), R_DESCRIPTION(rc));
    return false;
}

void SleepWatch::Stop()
{
    if(this->isStarted)
    {
        this->isStarted = false;
        eventFire(&this->stopEvent);
        threadWaitForExit(&this->thread);
        threadClose(&this->thread);
        eventClose(&this->stopEvent);
        pscmExit();
    }
}

void SleepWatch::CloseModule()
{
    pscPmModuleFinalize(&this->module);
    eventClose(&this->module.event);
    pscPmModuleClose(&this->module);
}

void SleepWatch::ThreadFunc(void* arg)
{
    static_cast<SleepWatch*>(arg)->Run();
}

void SleepWatch::Run()
{
    const Handle handles[] = {this->module.event.revent, this->stopEvent.revent};
    s32 index = 0;
    while(R_SUCCEEDED(svcWaitSynchronization(&index, handles, 2, UINT64_MAX)) && index == 0)
    {
        eventClear(&this->module.event);

        PscPmState state = PscPmState_Awake;
        std::uint32_t flags = 0;
        if(R_FAILED(pscPmModuleGetRequest(&this->module, &state, &flags)))
        {
            continue;
        }

        const bool isAwake = state == PscPmState_Awake;
        if(this->isAwake.exchange(isAwake) != isAwake)
        {
            eventFire(this->changeEvent);
        }
        for(int i = 0; !isAwake && this->IsBusy() && i < MaxBusyIntervals; i++)
        {
            svcSleepThread(BusyIntervalNs);
        }
        pscPmModuleAcknowledge(&this->module, state);
    }
    this->CloseModule();
}
