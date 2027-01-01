#define NX_SERVICE_ASSUME_NON_DOMAIN
#include "restart.h"

#include <kaihen.h>
#include <ounceclk.h>
#include "service_guard.h"

namespace
{
    Service g_loader;
}

Result RequestRestart()
{
    Result rc = ServiceGuard::Open("ldr:ro", [] { return smGetService(&g_loader, "ldr:ro"); });
    if(R_FAILED(rc))
    {
        return rc;
    }

    Service hen;
    rc = kaihenAttachProcess(&g_loader);
    if(R_SUCCEEDED(rc))
    {
        rc = kaihenOpenHomebrewSession(&g_loader, &hen);
    }
    if(R_SUCCEEDED(rc))
    {
        const HenPluginName name = {OUNCECLK_PLUGIN_NAME};
        rc = henRunPluginAction(&hen, &name, HenPluginAction_Restart);
        serviceClose(&hen);
    }
    serviceClose(&g_loader);
    return rc;
}
