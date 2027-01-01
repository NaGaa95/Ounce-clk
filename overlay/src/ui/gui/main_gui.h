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

class MainGui : public BaseMenuGui
{
    protected:
        tsl::elm::ToggleListItem* enabledToggle;
        tsl::elm::ListItem* appProfileItem;
        tsl::elm::ListItem* globalOverrideItem;
        tsl::elm::ListItem* governorItem;

        void updateStates();

    public:
        void listUI() override;
        void refresh() override;
        const char* getActionOfX() override;
        const char* getActionOfY() override { return "Display"; }
        bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState& touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight) override;
};
