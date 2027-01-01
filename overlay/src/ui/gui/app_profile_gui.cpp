/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "app_profile_gui.h"

#include "../elements/fan_header.h"
#include "../format.h"
#include "fan_gui.h"
#include "fatal_gui.h"
#include "freq_choice.h"

namespace
{
    std::string formatHeaderFanProfile(std::uint8_t fanProfile)
    {
        return fanProfile == OunceClkFanProfile_None ? "" : formatListFanProfile(fanProfile);
    }
}

AppProfileGui::AppProfileGui(const OunceClkTitleProfileList& profileList)
{
    this->profileList = profileList;
}

void AppProfileGui::saveProfiles()
{
    Result rc = ounceclkIpcSetProfiles(&this->profileList);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcSetProfiles", rc);
    }
}

void AppProfileGui::setClock(tsl::elm::ListItem* listItem, OunceClkProfile profile, OunceClkModule module, std::uint32_t mhz)
{
    this->profileList.mhzMap[profile][module] = static_cast<std::uint16_t>(mhz);
    listItem->setValue(formatListFreqMHz(mhz));
    this->saveProfiles();
}

void AppProfileGui::setFanProfile(tsl::elm::ListItem* listItem, OunceClkProfile profile, std::uint32_t fanProfile)
{
    this->profileList.fanProfiles[profile] = static_cast<std::uint8_t>(fanProfile);
    listItem->setValue(formatHeaderFanProfile(this->profileList.fanProfiles[profile]));
    this->saveProfiles();
}

void AppProfileGui::addModuleListItem(OunceClkProfile profile, OunceClkModule module)
{
    tsl::elm::ListItem* listItem = new tsl::elm::ListItem(ounceclkFormatModule(module, true));
    listItem->setValue(formatListFreqMHz(this->profileList.mhzMap[profile][module]));
    this->addResettableItem(
        listItem,
        [this, listItem, profile, module] {
            openFreqChoice(
                this->profileList.mhzMap[profile][module] * 1000000U,
                profile,
                module,
                ounceclkFormatProfile(profile, true),
                [this, listItem, profile, module](std::uint32_t hz) { this->setClock(listItem, profile, module, hz / 1000000); }
            );
        },
        [this, listItem, profile, module] { this->setClock(listItem, profile, module, 0); }
    );
}

void AppProfileGui::addHeader(OunceClkProfile profile)
{
    const std::string name = ounceclkFormatProfile(profile, true);
    FanHeader* header = new FanHeader(name);
    header->setValue(formatHeaderFanProfile(this->profileList.fanProfiles[profile]));
    this->addResettableItem(
        header,
        [this, header, profile, name] {
            FanGui::openProfileChoice(name + " " + ult::DIVIDER_SYMBOL + " Fan Profile", this->profileList.fanProfiles[profile], true, [this, header, profile](std::uint32_t fanProfile) {
                this->setFanProfile(header, profile, fanProfile);
            });
        },
        [this, header, profile] { this->setFanProfile(header, profile, OunceClkFanProfile_None); },
        profile == OunceClkProfile_Docked ? FanHeader::FirstHeight : FanHeader::Height
    );
}

void AppProfileGui::addProfileUI(OunceClkProfile profile)
{
    this->addHeader(profile);
    this->addModuleListItem(profile, OunceClkModule_CPU);
    this->addModuleListItem(profile, OunceClkModule_GPU);
    this->addModuleListItem(profile, OunceClkModule_MEM);
}

void AppProfileGui::listUI()
{
    // Avoids the gap above a list that starts with an item
    this->listElement->addItem(new tsl::elm::CustomDrawer([](tsl::gfx::Renderer*, s32, s32, s32, s32) {}), 1);
    this->addProfileUI(OunceClkProfile_Docked);
    this->addProfileUI(OunceClkProfile_Handheld);
    this->addProfileUI(OunceClkProfile_HandheldCharging);
    this->addProfileUI(OunceClkProfile_HandheldChargingOfficial);
    this->listElement->jumpToItem(ounceclkFormatModule(OunceClkModule_CPU, true));
}

void AppProfileGui::changeTo(std::uint64_t applicationId)
{
    OunceClkTitleProfileList profileList;
    Result rc = ounceclkIpcGetProfiles(applicationId, &profileList);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcGetProfiles", rc);
        return;
    }

    tsl::changeTo<AppProfileGui>(profileList);
}

void AppProfileGui::update()
{
    BaseMenuGui::update();

    if(this->status && this->profileList.tid != this->status->applicationId)
    {
        tsl::changeTo<FatalGui>(
            "Application changed\n\n"
            "\n"
            "The running application changed\n\n"
            "while editing was going on.",
            ""
        );
    }
}
