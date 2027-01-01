/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "display.h"

#include <ultra.hpp>

namespace
{
    constexpr const char* DisplaySection = "display";

    constexpr struct
    {
        const char* name;
        const char* key;
        bool isShownByDefault = true;
    } Items[DisplayItem_EnumMax] = {
        {"Requested CPU Clock", "requested_cpu_clock"},
        {"Voltages", "voltages"},
        {"SOC/PCB/Skin Temps", "board_temperatures"},
        {"Fan", "fan"},
        {"Fan Speed in RPM", "fan_rpm", false},
        {"Battery Power", "battery_power"},
        {"CPU Cores", "cpu_cores"},
    };

    bool g_isLoaded = false;
    bool g_isShown[DisplayItem_EnumMax];
}

const char* displayFormatItem(DisplayItem item)
{
    return Items[item].name;
}

bool displayIsShown(DisplayItem item)
{
    if(!g_isLoaded)
    {
        g_isLoaded = true;
        for(int i = 0; i < DisplayItem_EnumMax; i++)
        {
            const std::string value = ult::parseValueFromIniSection(OVERLAY_CONFIG_PATH, DisplaySection, Items[i].key);
            g_isShown[i] = value.empty() ? Items[i].isShownByDefault : value != "0";
        }
    }
    return g_isShown[item];
}

void displaySetShown(DisplayItem item, bool isShown)
{
    g_isShown[item] = isShown;
    ult::setIniFileValue(OVERLAY_CONFIG_PATH, DisplaySection, Items[item].key, isShown ? "1" : "0");
}
