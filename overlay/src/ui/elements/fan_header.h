#pragma once

#include <tesla.hpp>
#include "fan_rgba_bin.h"

class FanHeader : public tsl::elm::ListItem
{
    public:
        static constexpr u16 Height = 63;
        static constexpr u16 FirstHeight = 40;

        explicit FanHeader(const std::string& title) : tsl::elm::ListItem(title), header(title) {}

        void draw(tsl::gfx::Renderer* renderer) override
        {
            this->header.setBoundaries(this->getX(), this->getY(), this->getWidth(), this->getHeight());
            this->header.draw(renderer);

            const s32 x = this->getX() + this->getWidth() - RightMargin - this->getFanWidth(renderer);
            const s32 bottom = this->getBottomBound();
            renderer->drawBitmapNative(x, bottom - CenterToBottom - IconSize / 2, IconPixels, IconPixels, fan_rgba_bin);
            renderer->drawString(this->m_value, false, x + IconSize + Gap, bottom - TextToBottom, FontSize, tsl::onTextColor);
        }

        void drawSeparators(tsl::gfx::Renderer*) override {}

        void drawFocusBackground(tsl::gfx::Renderer* renderer) override
        {
            this->drawAroundFan(renderer, [this, renderer] { tsl::elm::ListItem::drawFocusBackground(renderer); });
        }

        void drawHighlight(tsl::gfx::Renderer* renderer) override
        {
            this->drawAroundFan(renderer, [this, renderer] { tsl::elm::ListItem::drawHighlight(renderer); });
        }

        void drawClickFlash(tsl::gfx::Renderer* renderer) override
        {
            this->drawAroundFan(renderer, [this, renderer] { tsl::elm::ListItem::drawClickFlash(renderer); });
        }

        // addItem() sets the height
        void layout(u16, u16, u16, u16) override {}

    private:
        static constexpr s32 CenterToBottom = 22;
        static constexpr s32 TextToBottom = 16;
        static constexpr s32 FontSize = 16;
        static constexpr s32 RightMargin = 7;
        static constexpr s32 IconSize = 22;
        static constexpr s32 IconPixels = 33; // IconSize * 1.5
        static constexpr s32 Gap = 6;

        s32 getFanWidth(tsl::gfx::Renderer* renderer) const
        {
            return IconSize + (this->m_value.empty() ? 0 : Gap + renderer->getTextDimensions(this->m_value, false, FontSize).first);
        }

        template <typename Draw>
        void drawAroundFan(tsl::gfx::Renderer* renderer, Draw draw)
        {
            constexpr s32 left = 8, right = 10, rowHeight = 30;
            const s32 x = this->getX(), y = this->getY(), width = this->getWidth(), height = this->getHeight();
            const s32 fanWidth = this->getFanWidth(renderer);
            this->setBoundaries(x + width - RightMargin - fanWidth - left, y + height - CenterToBottom - rowHeight / 2, fanWidth + left + right, rowHeight);
            draw();
            this->setBoundaries(x, y, width, height);
        }

        tsl::elm::CategoryHeader header;
};
