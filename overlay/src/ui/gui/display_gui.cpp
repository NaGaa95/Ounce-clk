/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "display_gui.h"

#include "../display.h"

void DisplayGui::listUI()
{
    this->listElement->addItem(new tsl::elm::CategoryHeader("Display"));
    for(int i = 0; i < DisplayItem_EnumMax; i++)
    {
        const DisplayItem item = static_cast<DisplayItem>(i);
        tsl::elm::ToggleListItem* toggle = new tsl::elm::ToggleListItem(displayFormatItem(item), displayIsShown(item));
        toggle->setStateChangedListener([this, item](bool state) {
            displaySetShown(item, state);
            this->lastStatusUpdate = 0;
        });
        this->listElement->addItem(toggle);
    }
}
