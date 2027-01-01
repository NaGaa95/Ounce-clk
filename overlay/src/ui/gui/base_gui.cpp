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
#include "check_rgba_bin.h"
#include "logo_rgba_bin.h"
#include "update_rgba_bin.h"
#include "../../updater.h"

#define LOGO_WIDTH 156
#define LOGO_HEIGHT 39
#define LOGO_X 18
#define LOGO_Y 21

#define UPDATE_X (LOGO_X + LOGO_WIDTH + 8)
#define UPDATE_Y 31
#define UPDATE_PIXELS 33 // 22 on the page

#define VERSION_END_X (static_cast<s32>(tsl::cfg::FramebufferWidth) - LOGO_X)
#define VERSION_Y 50
#define VERSION_FONT_SIZE 15

void BaseGui::preDraw(tsl::gfx::Renderer* renderer)
{
    renderer->drawBitmap(LOGO_X, LOGO_Y, LOGO_WIDTH, LOGO_HEIGHT, logo_rgba_bin);
    const s32 versionWidth = renderer->getTextDimensions(TARGET_VERSION, false, VERSION_FONT_SIZE).first;
    renderer->drawString(TARGET_VERSION, false, VERSION_END_X - versionWidth, VERSION_Y, VERSION_FONT_SIZE, tsl::bannerVersionTextColor);

    const Updater::State state = Updater::GetState();
    if(state == Updater::State::Checking || state == Updater::State::Available)
    {
        renderer->drawBitmapNative(UPDATE_X, UPDATE_Y, UPDATE_PIXELS, UPDATE_PIXELS, state == Updater::State::Checking ? check_rgba_bin : update_rgba_bin);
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
