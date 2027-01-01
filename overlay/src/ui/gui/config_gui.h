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

#include <initializer_list>

#include "base_menu_gui.h"

class ConfigGui : public BaseMenuGui
{
    public:
        void refresh() override;

    protected:
        bool loadConfig();
        void setConfigValue(OunceClkConfigValue val, std::uint32_t input);
        void addToggle(OunceClkConfigValue val);
        void addTrackbar(OunceClkConfigValue val, std::initializer_list<std::string> names, std::initializer_list<std::uint32_t> inputs);

        OunceClkConfigValueList configList {};

    private:
        tsl::elm::ToggleListItem* toggles[OunceClkConfigValue_EnumMax] {};
        u8 frameCounter = 0;
};
