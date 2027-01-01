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

#include <functional>
#include <optional>

#include "base_gui.h"

class BaseMenuGui : public BaseGui
{
    protected:
        std::optional<OunceClkStatus> status;
        std::uint64_t lastStatusUpdate = 0;
        tsl::elm::List* listElement = nullptr;

    public:
        void preDraw(tsl::gfx::Renderer* renderer) override;
        u16 getHeaderHeight() override;
        tsl::elm::Element* baseUI() override;
        void refresh() override;
        virtual void listUI() = 0;

    protected:
        tsl::elm::ListItem* addPageItem(const char* name, std::function<void()> open);
        void addResettableItem(tsl::elm::ListItem* listItem, std::function<void()> open, std::function<void()> reset, u16 height = 0);
        static void confirmReset(tsl::elm::Element* element);

    private:
        enum Row
        {
            Row_Clocks = 0,
            Row_Real,
            Row_Voltages,
            Row_Temperatures,
            Row_Board,
            Row_Others,
            Row_Power,
            Row_Cores,
            Row_EnumMax
        };

        struct Cell
        {
            const char* label = nullptr;
            s32 labelWidth = 0;
            char text[32] = "";
            tsl::Color color = tsl::Color(0);
        };

        static bool isRowShown(int row);
        static s32 getRowY(int row);

        void updateCells(const OunceClkSensors& sensors);

        Cell applicationIdCell;
        Cell profileCell;
        bool isLimited = false;
        Cell cells[Row_EnumMax][3];
        Cell coreCells[OUNCECLK_CORE_COUNT];
};
