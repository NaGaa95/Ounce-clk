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

#define OVERLAY_CONFIG_PATH "sdmc:/config/Ounce-clk/overlay.ini"

enum DisplayItem
{
    DisplayItem_RequestedCpuClock = 0,
    DisplayItem_Voltages,
    DisplayItem_BoardTemperatures,
    DisplayItem_Fan,
    DisplayItem_FanRpm,
    DisplayItem_BatteryPower,
    DisplayItem_Cores,
    DisplayItem_EnumMax
};

const char* displayFormatItem(DisplayItem item);
bool displayIsShown(DisplayItem item);
void displaySetShown(DisplayItem item, bool isShown);
