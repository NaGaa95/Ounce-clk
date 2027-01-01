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

#include <algorithm>
#include <iterator>
#include <tesla.hpp>
#include "../gui/base_gui.h"

class BaseFrame : public tsl::elm::HeaderOverlayFrame
{
    public:
        BaseFrame(BaseGui* gui) : tsl::elm::HeaderOverlayFrame(gui->getHeaderHeight()) {
            this->gui = gui;
        }

        // Like the library's, but with up to four buttons at the bottom
        void draw(tsl::gfx::Renderer* renderer) override
        {
            const u16 height = this->gui->getHeaderHeight();
            ult::activeHeaderHeight = height + 1;
            if(this->m_headerHeight != height)
            {
                this->m_headerHeight = height;
                this->invalidate();
            }

            if(!renderer->drawGlassBackdrop())
            {
                if(!ult::refreshWallpaper.load(std::memory_order_acquire) && !ult::wallpaperData.empty() && ult::correctFrameSize)
                {
                    renderer->drawWallpaper();
                }
                else
                {
                    renderer->fillScreen(tsl::gfx::Renderer::a(tsl::defaultBackgroundColor));
                }
            }
            if(ult::useBottomLine)
            {
                renderer->drawRect(15, FooterY, tsl::cfg::FramebufferWidth - 30, 1, tsl::gfx::Renderer::a(tsl::bottomSeparatorColor));
            }
            this->drawButtons(renderer);
            if(this->m_contentElement)
            {
                this->m_contentElement->frame(renderer);
            }
            tsl::drawEdgeSeparator(renderer);
            this->gui->preDraw(renderer);
        }

    protected:
        BaseGui* gui;

    private:
        static constexpr s32 FooterY = 647;
        static constexpr s32 FooterHeight = 73;

        void drawButtons(tsl::gfx::Renderer* renderer)
        {
            const struct
            {
                const char* symbol;
                const char* name;
                std::atomic<float>* touchWidth;
                bool isTouched;
            } buttons[] = {
                {"\uE0E1", ult::BACK.c_str(), &ult::backWidth, ult::touchingBack},
                {"\uE0E0", ult::OK.c_str(), &ult::selectWidth, ult::touchingSelect},
                {"\uE0E3", this->gui->getActionOfY()},
                {"\uE0E2", this->gui->getActionOfX()},
            };
            const bool isFull = std::all_of(std::begin(buttons), std::end(buttons), [](const auto& button) { return button.name; });
            const u32 fontSize = isFull ? 20 : 23;
            const float gap = isFull ? 20 : renderer->getTextDimensions(ult::GAP_1, false, fontSize).first;
            ult::halfGap = gap / 2;

            float x = isFull ? 24 : 30;
            for(const auto& button : buttons)
            {
                if(!button.name)
                {
                    continue;
                }
                const std::string text = button.symbol + ult::GAP_2 + button.name;
                const float width = renderer->getTextDimensions(text, false, fontSize).first + gap;
                if(button.touchWidth)
                {
                    *button.touchWidth = width;
                }
                if(button.isTouched)
                {
                    renderer->drawRoundedRect(x + 2 - gap / 2, FooterY + 1, width - 1, FooterHeight, 12, tsl::gfx::Renderer::a(tsl::clickColor));
                }
                renderer->drawStringWithColoredSections(text, false, {button.symbol}, x, 693, fontSize, tsl::bottomTextColor, tsl::buttonColor);
                x += width;
            }
        }
};
