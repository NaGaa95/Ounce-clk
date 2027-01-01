#pragma once

#include "base_menu_gui.h"

class UpdateGui : public BaseMenuGui
{
    public:
        void listUI() override;
        void refresh() override;
        void update() override;
        bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState& touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight) override;

    private:
        void drawPage(tsl::gfx::Renderer* renderer, s32 x, s32 y, s32 width);

        std::vector<std::string> notes;
};
