/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "misc_gui.h"

#include <string>
#include "fan_gui.h"

namespace
{
    constexpr s32 SpeedoHeight = 74;
}

void MiscGui::addSpeedo()
{
    OunceClkSpeedo speedo;
    if(R_FAILED(ounceclkIpcGetSpeedo(&speedo)) || !speedo.cpuSpeedo)
    {
        return;
    }

    this->listElement->addItem(new tsl::elm::CategoryHeader("Speedo"));
    this->listElement->addItem(new tsl::elm::CustomDrawer([speedo](tsl::gfx::Renderer* renderer, s32 x, s32 y, s32, s32) {
        const auto drawRow = [renderer, x, y](int row, const char* label, const std::string& cpu, const std::string& soc) {
            const s32 textY = y + 20 + row * 22;
            renderer->drawString(label, false, x + 12, textY, SMALL_TEXT_SIZE, tsl::sectionTextColor);
            renderer->drawString(cpu, false, x + 117, textY, SMALL_TEXT_SIZE, row ? tsl::infoTextColor : tsl::sectionTextColor);
            renderer->drawString(soc, false, x + 202, textY, SMALL_TEXT_SIZE, row ? tsl::infoTextColor : tsl::sectionTextColor);
        };
        drawRow(0, "", "CPU", "SoC");
        drawRow(1, "Speedo", std::to_string(speedo.cpuSpeedo), std::to_string(speedo.socSpeedo));
        drawRow(2, "IDDQ", std::to_string(speedo.cpuIddq), std::to_string(speedo.socIddq));
    }), SpeedoHeight);
}

void MiscGui::listUI()
{
    if(!this->loadConfig())
    {
        return;
    }

    this->listElement->addItem(new tsl::elm::CategoryHeader("Settings"));

    this->addToggle(OunceClkConfigValue_AutoCpuBoost);
    this->addTrackbar(OunceClkConfigValue_CpuBoostModeMHz, {"1523 MHz", "1612 MHz", "1702 MHz"}, {1523, 1612, 1702});
    this->addTrackbar(
        OunceClkConfigValue_ThermalLimit,
        {"Off", "60 °C", "65 °C", "70 °C", "75 °C", "80 °C", "85 °C", "90 °C"},
        {0, 60, 65, 70, 75, 80, 85, 90}
    );
    this->addPageItem("Fan Control", [] { tsl::changeTo<FanGui>(); });

    this->addSpeedo();
}
