#pragma once

#include <switch.h>

#define KAIHEN_RESULT_PLUGIN_BUSY ((Result)0x95C)

struct HenPluginName { char name[64]; };
enum HenPluginAction { HenPluginAction_Restart = 3 };
Result kaihenAttachProcess(Service* ro);
Result kaihenOpenHomebrewSession(Service* ro, Service* out);
Result henRunPluginAction(Service* hen, const HenPluginName* name, HenPluginAction action);
