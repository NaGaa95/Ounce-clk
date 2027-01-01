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
#include <tesla.hpp>

class BaseList : public tsl::elm::List
{
    public:
        void layout(u16 parentX, u16 parentY, u16 parentWidth, u16 parentHeight) override
        {
            tsl::elm::List::layout(parentX, parentY, parentWidth, parentHeight);
            if(this->getHeight() == this->lastHeight)
            {
                return;
            }
            this->lastHeight = this->getHeight();

            // Keep the focused item in sight
            this->setFocusedIndex(this->m_focusedIndex);
            const float maxOffset = std::max(0.0f, static_cast<float>(this->m_listHeight - this->lastHeight));
            this->m_offset = this->m_nextOffset = std::min(this->m_nextOffset, maxOffset);
            tsl::elm::List::layout(parentX, parentY, parentWidth, parentHeight);
        }

    private:
        s32 lastHeight = 0;
};
