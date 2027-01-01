#pragma once

#include <switch.h>

// For std::scoped_lock
class LockableMutex
{
  public:
    LockableMutex() { mutexInit(&this->mutex); }
    LockableMutex(const LockableMutex&) = delete;
    LockableMutex& operator=(const LockableMutex&) = delete;

    void lock() { mutexLock(&this->mutex); }
    void unlock() { mutexUnlock(&this->mutex); }

  private:
    Mutex mutex;
};
