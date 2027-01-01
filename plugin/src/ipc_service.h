/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#pragma once

#include <switch.h>
#include <kaihen/plugin.h>
#include "clock_manager.h"
#include "config.h"

// Runs in its own thread, so no SD card access in here
class IpcService
{
  public:
    IpcService(Config* config, ClockManager* clockManager) : config(config), clockManager(clockManager) {}

    Result Start(Handle controlSession);
    void Stop();
    Handle GetExitEvent() const { return this->exitEvent; }
    Event* GetWakeEvent() { return &this->wakeEvent; }

  private:
    static Result HandleCommand(u32 cmd, const void* in, size_t inSize, void* out, size_t* outSize, void* context);
    Result Dispatch(u32 cmd, const void* in, size_t inSize, void* out, size_t* outSize);

    Config* const config;
    ClockManager* const clockManager;
    PluginService service = {};
    Event wakeEvent = {};
    ::Handle exitEvent = INVALID_HANDLE;
};
