#pragma once

#include <atomic>
#include <switch.h>

// Using the fan while the console goes to sleep can keep it from waking up
class SleepWatch
{
  public:
    bool Start(Event* changeEvent);
    void Stop();

    bool IsAwake() const { return this->isAwake; }
    // Delays the sleep mode. Set it before asking IsAwake().
    void SetBusy(bool newIsBusy) { this->isBusy = newIsBusy; }
    // The same for the main loop
    void SetSampling(bool newIsSampling) { this->isSampling = newIsSampling; }

  private:
    static void ThreadFunc(void* arg);
    void Run();
    void CloseModule();
    bool IsBusy() const { return this->isBusy || this->isSampling; }

    bool hasTried = false;
    bool isStarted = false;
    std::atomic_bool isAwake = true;
    std::atomic_bool isBusy = false;
    std::atomic_bool isSampling = false;
    Event* changeEvent = nullptr;
    PscPmModule module = {};
    Thread thread = {};
    Event stopEvent = {};
};
