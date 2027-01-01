/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "governor_gui.h"

void GovernorGui::listUI()
{
    if(!this->loadConfig())
    {
        return;
    }

    this->listElement->addItem(new tsl::elm::CategoryHeader("Governor"));

    this->addToggle(OunceClkConfigValue_CpuGovernor);
    this->addTrackbar(
        OunceClkConfigValue_CpuGovernorMinMHz,
        {"409 MHz", "512 MHz", "614 MHz", "716 MHz", "819 MHz", "921 MHz", "998 MHz", "1100 MHz"},
        {409, 512, 614, 716, 819, 921, 998, 1100}
    );

    this->addToggle(OunceClkConfigValue_GpuGovernor);
    this->addTrackbar(
        OunceClkConfigValue_GpuGovernorMinMHz,
        {"306 MHz", "408 MHz", "510 MHz", "561 MHz", "612 MHz", "714 MHz", "816 MHz", "918 MHz"},
        {306, 408, 510, 561, 612, 714, 816, 918}
    );
}
