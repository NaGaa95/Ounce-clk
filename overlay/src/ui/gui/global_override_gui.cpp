/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "global_override_gui.h"

#include "../format.h"
#include "fatal_gui.h"
#include "freq_choice.h"

void GlobalOverrideGui::setOverride(OunceClkModule module, std::uint32_t hz)
{
    Result rc = ounceclkIpcSetOverride(module, hz);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcSetOverride", rc);
        return;
    }

    this->lastStatusUpdate = armGetSystemTick();
    if(this->status)
    {
        this->status->overrideFreqs[module] = hz;
    }
    this->listHz[module] = hz;
    this->listItems[module]->setValue(formatListFreqHz(hz));
}

void GlobalOverrideGui::addModuleListItem(OunceClkModule module)
{
    tsl::elm::ListItem* listItem = new tsl::elm::ListItem(ounceclkFormatModule(module, true));
    listItem->setValue(formatListFreqMHz(0));
    this->addResettableItem(
        listItem,
        [this, module] {
            const OunceClkProfile profile = this->status ? static_cast<OunceClkProfile>(this->status->profile) : OunceClkProfile_EnumMax;
            openFreqChoice(this->listHz[module], profile, module, "Temporary Overrides", [this, module](std::uint32_t hz) { this->setOverride(module, hz); });
        },
        [this, module] { this->setOverride(module, 0); }
    );
    this->listItems[module] = listItem;
}

void GlobalOverrideGui::listUI()
{
    this->listElement->addItem(new tsl::elm::CategoryHeader("Temporary Overrides"));
    this->addModuleListItem(OunceClkModule_CPU);
    this->addModuleListItem(OunceClkModule_GPU);
    this->addModuleListItem(OunceClkModule_MEM);
}

void GlobalOverrideGui::refresh()
{
    BaseMenuGui::refresh();
    if(this->status)
    {
        for(int m = 0; m < OunceClkModule_EnumMax; m++)
        {
            if(this->listHz[m] != this->status->overrideFreqs[m])
            {
                this->listItems[m]->setValue(formatListFreqHz(this->status->overrideFreqs[m]));
                this->listHz[m] = this->status->overrideFreqs[m];
            }
        }
    }
}
