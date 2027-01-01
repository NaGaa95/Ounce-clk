/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "config_gui.h"

#include "fatal_gui.h"

#include <algorithm>
#include <vector>

bool ConfigGui::loadConfig()
{
    Result rc = ounceclkIpcGetConfigValues(&this->configList);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcGetConfigValues", rc);
        return false;
    }

    return true;
}

void ConfigGui::setConfigValue(OunceClkConfigValue val, std::uint32_t input)
{
    Result rc = ounceclkIpcSetConfigValue(val, input);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcSetConfigValue", rc);
        return;
    }

    this->configList.values[val] = input;
    this->lastStatusUpdate = armGetSystemTick();
}

void ConfigGui::addToggle(OunceClkConfigValue val)
{
    tsl::elm::ToggleListItem* toggle = new tsl::elm::ToggleListItem(ounceclkFormatConfigValue(val, true), this->configList.values[val] != 0);
    toggle->setStateChangedListener([this, val](bool state) {
        this->setConfigValue(val, state ? 1 : 0);
    });
    this->listElement->addItem(toggle);
    this->toggles[val] = toggle;
}

void ConfigGui::addTrackbar(OunceClkConfigValue val, std::initializer_list<std::string> names, std::initializer_list<std::uint32_t> inputs)
{
    tsl::elm::NamedStepTrackBar* trackbar = new tsl::elm::NamedStepTrackBar("", names, true, ounceclkFormatConfigValue(val, true));

    const std::vector<std::uint32_t> steps = inputs;
    const auto next = std::upper_bound(steps.begin(), steps.end(), this->configList.values[val]);
    trackbar->setProgress(static_cast<u16>(next - steps.begin() - 1));
    trackbar->setValueChangedListener([this, val, steps](u16 value) { this->setConfigValue(val, steps[value]); });
    this->listElement->addItem(trackbar);
}

void ConfigGui::refresh()
{
    BaseMenuGui::refresh();

    if(this->status && ++this->frameCounter >= 60)
    {
        this->frameCounter = 0;
        if(!this->loadConfig())
        {
            return;
        }

        for(int val = 0; val < OunceClkConfigValue_EnumMax; val++)
        {
            if(this->toggles[val] != nullptr)
            {
                this->toggles[val]->setState(this->configList.values[val] != 0);
            }
        }
    }
}
