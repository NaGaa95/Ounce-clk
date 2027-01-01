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

#include "choice_gui.h"
#include "config_gui.h"

class FanGui : public ConfigGui
{
    public:
        void listUI() override;
        void update() override;
        const char* getActionOfY() override;

        static void openProfileChoice(const std::string& title, std::uint32_t chosen, bool isForTitle, ChoiceListener listener);

    protected:
        void addPoint(int index);
        void setPoint(int index, std::uint32_t percent);
        void addPreset();

        std::uint32_t profile = 0;
        OunceClkFanCurve curve {};
        tsl::elm::ListItem* profileItem = nullptr;
};
