/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "freq_choice.h"

#include "../format.h"
#include "fatal_gui.h"

void openFreqChoice(std::uint32_t selectedHz, OunceClkProfile profile, OunceClkModule module, const std::string& target, ChoiceListener listener)
{
    std::uint32_t hzList[OUNCECLK_FREQ_LIST_MAX];
    std::uint32_t hzCount = 0;
    Result rc = ounceclkIpcGetFreqList(module, hzList, OUNCECLK_FREQ_LIST_MAX, &hzCount);
    if(R_FAILED(rc))
    {
        FatalGui::openWithResultCode("ounceclkIpcGetFreqList", rc);
        return;
    }

    std::vector<Choice> choices = {{0, formatListFreqHz(0)}};
    const std::uint32_t maxMHz = ounceclkGetMaxMHz(profile, module);
    if(maxMHz)
    {
        selectedHz = std::min(selectedHz, maxMHz * 1000000U);
    }
    for(std::uint32_t i = 0; i < hzCount; i++)
    {
        const std::uint32_t hz = hzList[i];
        if(maxMHz && hz / 1000000 > maxMHz)
        {
            break;
        }
        choices.push_back({hz, formatListFreqHz(hz)});
        selectedHz = hz / 1000000 == selectedHz / 1000000 ? hz : selectedHz;
    }
    tsl::changeTo<ChoiceGui>(ounceclkFormatModule(module, true), target, choices, selectedHz, listener);
}
