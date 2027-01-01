#include "simulation.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#include <switch.h>
#include "console.h"

namespace
{
    constexpr std::uint64_t Never = UINT64_MAX;

    struct SimulatedThread
    {
        std::thread thread;
        std::condition_variable turn;
        ThreadFunc func = nullptr;
        void* arg = nullptr;
        bool isMyTurn = false;
        bool isDone = false;
        std::uint64_t wakeNs = Never;
        const void* object = nullptr;
        bool wasWoken = false;
        int core = 0;
    };

    struct SimulatedEvent
    {
        bool isSignaled;
        bool autoclear;
    };

    std::mutex g_lock;
    std::list<SimulatedThread*> g_threads;
    thread_local SimulatedThread* t_self = nullptr;
    std::uint64_t g_now = 0;
    std::mt19937 g_random;
    std::map<Handle, SimulatedEvent> g_events;
    Handle g_nextHandle = 1;

    SimulatedThread* PickNext()
    {
        std::uint64_t firstNs = Never;
        for(const SimulatedThread* thread : g_threads)
        {
            firstNs = std::min(firstNs, thread->isDone ? Never : thread->wakeNs);
        }
        if(firstNs == Never)
        {
            std::fprintf(stderr, "All threads wait for each other at %.3f s\n", g_now / 1e9);
            std::_Exit(2);
        }
        g_now = std::max(g_now, firstNs);

        std::vector<SimulatedThread*> ready;
        for(SimulatedThread* thread : g_threads)
        {
            if(!thread->isDone && thread->wakeNs <= g_now)
            {
                ready.push_back(thread);
            }
        }
        return ready[g_random() % ready.size()];
    }

    void GiveTurn(std::unique_lock<std::mutex>& lock)
    {
        SimulatedThread* const self = t_self;
        SimulatedThread* const next = PickNext();
        if(next != self)
        {
            self->isMyTurn = false;
            next->isMyTurn = true;
            next->turn.notify_one();
            if(self->isDone)
            {
                return;
            }
            self->turn.wait(lock, [self] { return self->isMyTurn; });
        }
        self->wakeNs = Never;
        self->object = nullptr;
    }

    void Run(SimulatedThread* self)
    {
        t_self = self;
        {
            std::unique_lock lock{g_lock};
            self->turn.wait(lock, [self] { return self->isMyTurn; });
            self->wakeNs = Never;
        }
        self->func(self->arg);
        Simulation::Wake(self);
        std::unique_lock lock{g_lock};
        self->isDone = true;
        GiveTurn(lock);
    }
}

void Simulation::Start(std::uint32_t seed)
{
    g_random.seed(seed);
    t_self = new SimulatedThread;
    t_self->isMyTurn = true;
    g_threads.push_back(t_self);
    g_now = Sec;
}

std::uint64_t Simulation::Now()
{
    return g_now;
}

std::uint32_t Simulation::Random(std::uint32_t max)
{
    return max ? g_random() % max : 0;
}

bool Simulation::Wait(const void* object, std::uint64_t timeoutNs)
{
    std::unique_lock lock{g_lock};
    t_self->object = object;
    t_self->wasWoken = false;
    t_self->wakeNs = timeoutNs > Never - g_now ? Never : g_now + timeoutNs;
    GiveTurn(lock);
    return t_self->wasWoken;
}

void Simulation::Sleep(std::uint64_t ns)
{
    Wait(nullptr, ns);
}

void Simulation::Wake(const void* object)
{
    std::unique_lock lock{g_lock};
    for(SimulatedThread* thread : g_threads)
    {
        if(object && thread->object == object && !thread->wasWoken)
        {
            thread->wasWoken = true;
            thread->wakeNs = g_now;
        }
    }
}

void Simulation::Call()
{
    Sleep(5 * Us + Random(60) * Us);
}

int Simulation::GetThreadCount()
{
    int count = 0;
    for(const SimulatedThread* thread : g_threads)
    {
        count += !thread->isDone;
    }
    return count;
}

u64 armGetSystemTick()
{
    return g_now / 32;
}

u64 armTicksToNs(u64 ticks)
{
    return ticks * 32;
}

void svcSleepThread(s64 ns)
{
    Simulation::Sleep(static_cast<std::uint64_t>(ns));
}

void mutexInit(Mutex* mutex)
{
    mutex->isLocked = false;
}

void mutexLock(Mutex* mutex)
{
    while(mutex->isLocked)
    {
        Simulation::Wait(mutex, Never);
    }
    mutex->isLocked = true;
}

void mutexUnlock(Mutex* mutex)
{
    mutex->isLocked = false;
    Simulation::Wake(mutex);
}

Result eventCreate(Event* event, bool autoclear)
{
    const Handle handle = g_nextHandle++;
    g_events[handle] = {false, autoclear};
    *event = {handle, handle, autoclear};
    return 0;
}

void eventClose(Event* event)
{
    g_events.erase(event->revent);
    *event = {};
}

Result svcSignalEvent(Handle handle)
{
    g_events.at(handle).isSignaled = true;
    Simulation::Wake(&g_events);
    return 0;
}

Result eventFire(Event* event)
{
    return svcSignalEvent(event->wevent);
}

Result eventClear(Event* event)
{
    g_events.at(event->revent).isSignaled = false;
    return 0;
}

Result svcWaitSynchronization(s32* index, const Handle* handles, s32 count, u64 timeoutNs)
{
    const std::uint64_t endNs = timeoutNs > Never - g_now ? Never : g_now + timeoutNs;
    while(true)
    {
        for(s32 i = 0; i < count; i++)
        {
            if(g_events.at(handles[i]).isSignaled)
            {
                *index = i;
                return 0;
            }
        }
        if(g_now >= endNs)
        {
            return KERNELRESULT(TimedOut);
        }
        Simulation::Wait(&g_events, endNs == Never ? Never : endNs - g_now);
    }
}

Result eventWait(Event* event, u64 timeoutNs)
{
    s32 index = 0;
    const Result rc = svcWaitSynchronization(&index, &event->revent, 1, timeoutNs);
    if(R_SUCCEEDED(rc) && event->autoclear)
    {
        eventClear(event);
    }
    return rc;
}

Result threadCreate(Thread* thread, ThreadFunc func, void* arg, void*, std::size_t, int priority, int)
{
    // The system doesn't allow all of them
    if(priority < 0x20)
    {
        return MAKERESULT(1, 112);
    }

    SimulatedThread* const simulatedThread = new SimulatedThread;
    simulatedThread->func = func;
    simulatedThread->arg = arg;
    thread->thread = simulatedThread;
    return 0;
}

Result threadStart(Thread* thread)
{
    SimulatedThread* const simulatedThread = static_cast<SimulatedThread*>(thread->thread);
    std::unique_lock lock{g_lock};
    simulatedThread->wakeNs = g_now;
    simulatedThread->thread = std::thread(Run, simulatedThread);
    g_threads.push_back(simulatedThread);
    return 0;
}

Result threadWaitForExit(Thread* thread)
{
    SimulatedThread* const simulatedThread = static_cast<SimulatedThread*>(thread->thread);
    while(!simulatedThread->isDone)
    {
        Simulation::Wait(simulatedThread, 10 * Simulation::Ms);
    }
    return 0;
}

Result threadClose(Thread* thread)
{
    SimulatedThread* const simulatedThread = static_cast<SimulatedThread*>(thread->thread);
    if(simulatedThread->thread.joinable())
    {
        simulatedThread->thread.join();
    }
    g_threads.remove(simulatedThread);
    delete simulatedThread;
    thread->thread = nullptr;
    return 0;
}

Result svcSetThreadCoreMask(Handle, s32 core, u32 mask)
{
    if(!(mask & Console::Get().allowedCores))
    {
        return MAKERESULT(1, 113);
    }
    t_self->core = core;
    return 0;
}

Result svcGetInfo(u64* out, u32 type, Handle, u64)
{
    if(type == InfoType_ProgramId)
    {
        *out = Console::Get().pluginProgramId;
        return 0;
    }
    if(type != InfoType_IdleTickCount)
    {
        return MAKERESULT(1, 120);
    }
    *out = Console::Get().GetIdleNs(t_self->core) / 32;
    return 0;
}
