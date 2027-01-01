/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "main_gui.h"

#include "fatal_gui.h"
#include "app_profile_gui.h"
#include "display_gui.h"
#include "global_override_gui.h"
#include "governor_gui.h"
#include "misc_gui.h"
#include "update_gui.h"
#include "../../updater.h"

#include <algorithm>
#include <iterator>

namespace
{
    // Without the space the library draws a spinner
    constexpr const char* ActiveSymbol = " \u25CF";

    void setActive(tsl::elm::ListItem* listItem, bool active)
    {
        listItem->setValue(active ? std::string(ActiveSymbol) : ult::DROPDOWN_SYMBOL);
    }

    bool isUsed(const OunceClkTitleProfileList& profiles, OunceClkProfile profile)
    {
        for(; OUNCECLK_ENUM_VALID(OunceClkProfile, profile); profile = ounceclkGetFallbackProfile(profile))
        {
            const auto& clocks = profiles.mhzMap[profile];
            if(profiles.fanProfiles[profile] || std::any_of(std::begin(clocks), std::end(clocks), [](std::uint16_t mhz) { return mhz != 0; }))
            {
                return true;
            }
        }
        return false;
    }
}

void MainGui::listUI()
{
    this->enabledToggle = new tsl::elm::ToggleListItem("Enable", true);
    this->enabledToggle->setStateChangedListener([this](bool state) {
        Result rc = ounceclkIpcSetEnabled(state);
        if(R_FAILED(rc))
        {
            FatalGui::openWithResultCode("ounceclkIpcSetEnabled", rc);
            return;
        }

        this->lastStatusUpdate = armGetSystemTick();
        if(this->status)
        {
            this->status->flags = (this->status->flags & ~OunceClkStatusFlag_Enabled) | (state ? OunceClkStatusFlag_Enabled : 0);
        }
    });
    this->listElement->addItem(this->enabledToggle);

    this->appProfileItem = this->addPageItem("Edit App Profile", [this] { AppProfileGui::changeTo(this->status->applicationId); });

    this->globalOverrideItem = this->addPageItem("Temporary Overrides", [] { tsl::changeTo<GlobalOverrideGui>(); });

    this->listElement->addItem(new tsl::elm::CategoryHeader("Advanced"));

    this->governorItem = this->addPageItem("Governor", [] { tsl::changeTo<GovernorGui>(); });
    this->addPageItem("Settings", [] { tsl::changeTo<MiscGui>(); });
}

void MainGui::updateStates()
{
    OunceClkTitleProfileList profiles;
    const OunceClkProfile profile = static_cast<OunceClkProfile>(this->status->profile);
    if(OUNCECLK_ENUM_VALID(OunceClkProfile, profile) && R_SUCCEEDED(ounceclkIpcGetProfiles(this->status->applicationId, &profiles)))
    {
        setActive(this->appProfileItem, isUsed(profiles, profile));
    }

    setActive(this->globalOverrideItem, std::any_of(
        std::begin(this->status->overrideFreqs),
        std::end(this->status->overrideFreqs),
        [](std::uint32_t hz) { return hz != 0; }
    ));

    OunceClkConfigValueList config;
    if(R_SUCCEEDED(ounceclkIpcGetConfigValues(&config)))
    {
        setActive(this->governorItem, config.values[OunceClkConfigValue_CpuGovernor] || config.values[OunceClkConfigValue_GpuGovernor]);
    }
}

void MainGui::refresh()
{
    const std::uint64_t previousUpdate = this->lastStatusUpdate;
    BaseMenuGui::refresh();

    if(this->status)
    {
        this->enabledToggle->setState(this->status->flags & OunceClkStatusFlag_Enabled);

        if(this->lastStatusUpdate != previousUpdate)
        {
            this->updateStates();
        }
    }
}

const char* MainGui::getActionOfX()
{
    return Updater::GetState() == Updater::State::Available ? "Update" : nullptr;
}

bool MainGui::handleInput(u64 keysDown, u64 keysHeld, const HidTouchState& touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight)
{
    if((keysDown & HidNpadButton_Y) && this->status)
    {
        triggerRumbleClick.store(true, std::memory_order_release);
        triggerSettingsSound.store(true, std::memory_order_release);
        tsl::changeTo<DisplayGui>();
        return true;
    }
    if((keysDown & HidNpadButton_X) && this->getActionOfX())
    {
        triggerRumbleClick.store(true, std::memory_order_release);
        triggerSettingsSound.store(true, std::memory_order_release);
        tsl::changeTo<UpdateGui>();
        return true;
    }
    return false;
}
