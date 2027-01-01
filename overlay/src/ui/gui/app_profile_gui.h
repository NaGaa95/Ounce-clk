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

#include "base_menu_gui.h"

class AppProfileGui : public BaseMenuGui
{
    protected:
        OunceClkTitleProfileList profileList;

        void saveProfiles();
        void setClock(tsl::elm::ListItem* listItem, OunceClkProfile profile, OunceClkModule module, std::uint32_t mhz);
        void setFanProfile(tsl::elm::ListItem* listItem, OunceClkProfile profile, std::uint32_t fanProfile);
        void addModuleListItem(OunceClkProfile profile, OunceClkModule module);
        void addHeader(OunceClkProfile profile);
        void addProfileUI(OunceClkProfile profile);

    public:
        explicit AppProfileGui(const OunceClkTitleProfileList& profileList);
        void listUI() override;
        const char* getActionOfY() override { return "Reset"; }
        static void changeTo(std::uint64_t applicationId);
        void update() override;
};
