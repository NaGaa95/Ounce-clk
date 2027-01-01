/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#define TESLA_INIT_IMPL
#include <exception_wrap.hpp>
#include <tesla.hpp>

#include <ounceclk/client/ipc.h>
#include "ui/gui/fatal_gui.h"
#include "ui/gui/main_gui.h"
#include "updater.h"

class AppOverlay : public tsl::Overlay
{
    public:
        void exitServices() override
        {
            Updater::Stop();
            ounceclkIpcExit();
        }

        std::unique_ptr<tsl::Gui> loadInitialGui() override
        {
            Result rc = ounceclkIpcInitialize();
            if(R_FAILED(rc))
            {
                return initially<FatalGui>(
                    "Ounce-clk is not running.\n\n"
                    "\n"
                    "Please make sure it is correctly\n\n"
                    "installed and enabled.",
                    FatalGui::formatResultCode("ounceclkIpcInitialize", rc)
                );
            }

            OunceClkIpc_Version version;
            rc = ounceclkIpcGetVersion(&version);
            if(R_FAILED(rc))
            {
                return initially<FatalGui>(
                    "Could not connect to Ounce-clk.\n\n"
                    "\n"
                    "Please make sure it is correctly\n\n"
                    "installed and enabled.",
                    FatalGui::formatResultCode("ounceclkIpcGetVersion", rc)
                );
            }

            if(version.apiVersion != OUNCECLK_IPC_API_VERSION)
            {
                version.version[sizeof(version.version) - 1] = '\0';
                return initially<FatalGui>(
                    "The overlay and the plugin\n\n"
                    "are from different versions.\n\n"
                    "\n"
                    "Please reload kaiHEN,\n\n"
                    "or install both again.",
                    std::string("Overlay " TARGET_VERSION "\nPlugin ") + version.version
                );
            }

            Updater::Start();
            return initially<MainGui>();
        }
};

int main(int argc, char **argv)
{
    return tsl::loop<AppOverlay>(argc, argv);
}
