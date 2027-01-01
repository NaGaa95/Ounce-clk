/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "fatal_gui.h"

FatalGui::FatalGui(const std::string message, const std::string info)
{
    this->message = message;
    this->info = info;
}

std::string FatalGui::formatResultCode(const std::string& tag, Result rc)
{
    char rcStr[32];
    snprintf(rcStr, sizeof(rcStr), "\n\n[0x%x] %04d-%04d", rc, R_MODULE(rc), R_DESCRIPTION(rc));
    return tag + rcStr;
}

void FatalGui::openWithResultCode(const std::string& tag, Result rc)
{
    tsl::changeTo<FatalGui>(
        "Could not connect to Ounce-clk.\n\n"
        "\n"
        "Please make sure everything is\n\n"
        "correctly installed and enabled.",
        formatResultCode(tag, rc)
    );
}

tsl::elm::Element* FatalGui::baseUI()
{
    tsl::elm::CustomDrawer* drawer = new tsl::elm::CustomDrawer([this](tsl::gfx::Renderer* renderer, u16 x, u16 y, u16 w, u16 h) {
        renderer->drawString("\uE150", false, 40, 210, 40, TEXT_COLOR);
        renderer->drawString("Fatal error", false, 100, 210, 30, TEXT_COLOR);

        const s32 infoY = 310 + renderer->drawString(this->message, false, 40, 255, 23, TEXT_COLOR).second;
        renderer->drawString(this->info, false, 40, infoY, 18, DESC_COLOR);
    });

    return drawer;
}

bool FatalGui::handleInput(u64 keysDown, u64 keysHeld, const HidTouchState &touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight)
{
    if((keysDown & HidNpadButton_A) == HidNpadButton_A || (keysDown & HidNpadButton_B) == HidNpadButton_B)
    {
        tsl::Overlay::get()->close();
        return true;
    }

    return false;
}
