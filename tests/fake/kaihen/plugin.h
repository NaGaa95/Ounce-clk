#pragma once

#include <switch.h>

#define KAIHEN_PLUGIN_MESSAGE_SIZE 64
#define KAIHEN_RESULT_UNKNOWN_COMMAND ((Result)0x1BA0A)

typedef Result (*PluginServiceHandler)(u32 cmd, const void* in, std::size_t inSize, void* out, std::size_t* outSize, void* context);
struct PluginService { PluginServiceHandler handler; void* context; };
Result pluginRuntimeInitializeWithService(Handle* ready, Handle* controlSession);
void pluginRuntimeExit();
int pluginRunWithStack(int (*entry)(void*), void* context, std::size_t stackSize);
u64 pluginRunningApplication();
Result pluginServiceStart(PluginService* service, Handle controlSession, PluginServiceHandler handler, void* context);
Result pluginServiceAcceptExit(PluginService* service, Handle* outEvent);
Result pluginServiceStop(PluginService* service);
