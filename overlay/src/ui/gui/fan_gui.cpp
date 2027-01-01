/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "fan_gui.h"

#include "../format.h"
#include "fatal_gui.h"

namespace
{
    constexpr std::uint32_t PercentStep = 5;
    constexpr s32 PresetRowHeight = 22;

    std::string formatPoint(int index)
    {
        const char* const prefix = index == 0 ? "Up to " : index == OUNCECLK_FAN_POINT_COUNT - 1 ? "From " : "";
        return prefix + std::to_string(OUNCECLK_FAN_FIRST_CELSIUS + index * OUNCECLK_FAN_STEP_CELSIUS) + " °C";
    }
}

void FanGui::openProfileChoice(const std::string& title, std::uint32_t chosen, bool isForTitle, ChoiceListener listener)
{
    std::vector<Choice> choices;
    for(std::uint32_t i = isForTitle ? OunceClkFanProfile_None : OunceClkFanProfile_Silence; i < OunceClkFanProfile_EnumMax; i++)
    {
        choices.push_back({i, formatListFanProfile(static_cast<std::uint8_t>(i))});
    }
    tsl::changeTo<ChoiceGui>(title, "", choices, chosen, listener);
}

void FanGui::setPoint(int index, std::uint32_t percent)
{
    this->curve.percent[index] = static_cast<std::uint8_t>(percent);
    Result rc = ounceclkIpcSetFanCurve(&this->curve);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcSetFanCurve", rc);
    }
}

void FanGui::addPoint(int index)
{
    tsl::elm::NamedStepTrackBar* trackbar = new tsl::elm::NamedStepTrackBar(
        "",
        {"Off", "5%", "10%", "15%", "20%", "25%", "30%", "35%", "40%", "45%", "50%", "55%", "60%", "65%", "70%", "75%", "80%", "85%", "90%", "95%", "100%"},
        true,
        formatPoint(index)
    );
    trackbar->setProgress(this->curve.percent[index] / PercentStep);
    trackbar->setValueChangedListener([this, index](u16 value) { this->setPoint(index, value * PercentStep); });
    trackbar->setClickListener([this, trackbar, index](u64 keys) {
        if((keys & HidNpadButton_Y) != HidNpadButton_Y)
        {
            return false;
        }
        const std::uint8_t percent = ounceclkGetFanPreset(OunceClkFanProfile_Custom).percent[index];
        trackbar->setProgress(percent / PercentStep);
        this->setPoint(index, percent);
        confirmReset(trackbar);
        return true;
    });
    this->listElement->addItem(trackbar);
}

void FanGui::addPreset()
{
    const OunceClkFanCurve preset = ounceclkGetFanPreset(static_cast<OunceClkFanProfile>(this->profile));
    this->listElement->addItem(new tsl::elm::CustomDrawer([preset](tsl::gfx::Renderer* renderer, s32 x, s32 y, s32, s32) {
        for(int i = 0; i < OUNCECLK_FAN_POINT_COUNT; i++)
        {
            const s32 textY = y + 24 + i * PresetRowHeight;
            const std::string percent = preset.percent[i] ? std::to_string(preset.percent[i]) + "%" : "Off";
            renderer->drawString(formatPoint(i), false, x + 12, textY, SMALL_TEXT_SIZE, tsl::sectionTextColor);
            renderer->drawString(percent, false, x + 117, textY, SMALL_TEXT_SIZE, tsl::infoTextColor);
        }
    }), OUNCECLK_FAN_POINT_COUNT * PresetRowHeight + 16);
}

void FanGui::listUI()
{
    if(!this->loadConfig())
    {
        return;
    }
    this->profile = this->configList.values[OunceClkConfigValue_FanProfile];

    Result rc = ounceclkIpcGetFanCurve(&this->curve);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcGetFanCurve", rc);
        return;
    }

    this->listElement->addItem(new tsl::elm::CategoryHeader("Fan Control"));
    tsl::elm::ListItem* listItem = new tsl::elm::ListItem("Profile", formatListFanProfile(static_cast<std::uint8_t>(this->profile)));
    listItem->setClickListener([this, listItem](u64 keys) {
        if((keys & HidNpadButton_A) == HidNpadButton_A)
        {
            tsl::shiftItemFocus(listItem);
            openProfileChoice("Fan Profile", this->profile, false, [this](std::uint32_t value) {
                this->setConfigValue(OunceClkConfigValue_FanProfile, value);
            });
            return true;
        }

        return false;
    });
    this->listElement->addItem(listItem);
    this->profileItem = listItem;

    if(this->profile == OunceClkFanProfile_Default)
    {
        return;
    }

    tsl::elm::CategoryHeader* header = new tsl::elm::CategoryHeader("Fan Speed");
    header->setValue("by SOC temperature", tsl::sectionTextColor);
    this->listElement->addItem(header);
    if(this->profile != OunceClkFanProfile_Custom)
    {
        this->addPreset();
        return;
    }
    for(int i = 0; i < OUNCECLK_FAN_POINT_COUNT; i++)
    {
        this->addPoint(i);
    }
}

void FanGui::update()
{
    ConfigGui::update();

    if(this->configList.values[OunceClkConfigValue_FanProfile] != this->profile)
    {
        tsl::swapTo<FanGui>();
    }
}

const char* FanGui::getActionOfY()
{
    return this->profile == OunceClkFanProfile_Custom && this->getFocusedElement() != this->profileItem ? "Reset" : nullptr;
}
