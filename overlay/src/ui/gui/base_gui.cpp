/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "base_gui.h"

#include "../elements/base_frame.h"
#include "logo_rgba_bin.h"

#define LOGO_WIDTH 156
#define LOGO_HEIGHT 39
#define LOGO_X 18
#define LOGO_Y 21

#define VERSION_END_X (static_cast<s32>(tsl::cfg::FramebufferWidth) - LOGO_X)
#define VERSION_Y 50
#define VERSION_FONT_SIZE 15

void BaseGui::preDraw(tsl::gfx::Renderer* renderer)
{
    renderer->drawBitmap(LOGO_X, LOGO_Y, LOGO_WIDTH, LOGO_HEIGHT, logo_rgba_bin);
    const s32 versionWidth = renderer->getTextDimensions(TARGET_VERSION, false, VERSION_FONT_SIZE).first;
    renderer->drawString(TARGET_VERSION, false, VERSION_END_X - versionWidth, VERSION_Y, VERSION_FONT_SIZE, tsl::bannerVersionTextColor);

    if(const char* action = this->getActionOfY())
    {
        const s32 x = 30 + static_cast<s32>(ult::backWidth.load(std::memory_order_acquire) + ult::selectWidth.load(std::memory_order_acquire));
        renderer->drawStringWithColoredSections("\uE0E3" + ult::GAP_2 + action, false, {"\uE0E3"}, x, 693, 23, tsl::bottomTextColor, tsl::buttonColor);
    }
}

tsl::elm::Element* BaseGui::createUI()
{
    BaseFrame* rootFrame = new BaseFrame(this);
    rootFrame->setContent(this->baseUI());
    return rootFrame;
}

void BaseGui::update()
{
    this->refresh();
}
