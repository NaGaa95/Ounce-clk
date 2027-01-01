/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "base_menu_gui.h"
#include "../display.h"
#include "../elements/base_list.h"
#include "fatal_gui.h"

#include <algorithm>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace
{
    constexpr std::uint64_t RefreshIntervalNs = 500000000ULL;

    constexpr s32 LabelX = 23;
    constexpr s32 ValueX[3] = {63, 199, 340};
    constexpr s32 LabelEndX[3] = {0, 192, 332};
    constexpr s32 ProfileEndX = 423;
    constexpr s32 CoresX = 110;
    constexpr s32 CoreWidth = 44;

    constexpr s32 CardY = 106;
    constexpr s32 FirstRowY = 129;
    constexpr s32 RowHeight = 20;
    constexpr s32 GroupGap = 2;
    constexpr s32 CardPadding = 11;
    constexpr s32 HeaderPadding = 4;

    void formatText(char (&out)[32], const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        vsnprintf(out, sizeof(out), format, args);
        va_end(args);
    }

    void formatHz(char (&out)[32], std::uint32_t hz)
    {
        formatText(out, hz ? "%u.%u MHz" : "-", hz / 1000000U, (hz / 100000U) % 10U);
    }

    void formatMv(char (&out)[32], std::uint32_t uv, bool hasTenths = false)
    {
        const std::uint32_t tenths = (uv % 1000U) / 100U;
        formatText(out, !uv ? "-" : (hasTenths && tenths ? "%u.%u mV" : "%u mV"), uv / 1000U, tenths);
    }

    void formatPercent(char (&out)[32], std::uint8_t percent)
    {
        formatText(out, percent == OUNCECLK_LOAD_UNKNOWN ? "-" : "%u%%", percent);
    }

    void DrawCard(tsl::gfx::Renderer* renderer, s32 y, s32 height)
    {
        static constexpr s32 x = 14, width = 420, radius = 12;

        tsl::Switch2Wheel wheel;
        if(ult::useDynamicTableColors)
        {
            wheel = tsl::makeSwitch2Wheel(
                tsl::s2TableBorderColor1,
                tsl::s2TableBorderColor2,
                tsl::s2TableBorderColor3,
                tsl::s2TableBorderColor3Deep,
                tsl::s2TableBorderColor4,
                tsl::s2TableBorderColor4Deep,
                12.0f,
                true
            );
        }

        renderer->drawRoundedRect(x + 1, y + 1, width - 2, height - 2, radius, renderer->aWithOpacity(tsl::tableBGColor));
        renderer->drawBorderedRoundedRect(x, y, width, height, 1, radius, renderer->aWithOpacity(tsl::tableBorderColor), ult::useDynamicTableColors ? &wheel : nullptr);
    }
}

bool BaseMenuGui::isRowShown(int row)
{
    switch(row)
    {
        case Row_Voltages:
            return displayIsShown(DisplayItem_Voltages);
        case Row_Board:
            return displayIsShown(DisplayItem_BoardTemperatures);
        case Row_Others:
            return displayIsShown(DisplayItem_Voltages) || displayIsShown(DisplayItem_Fan);
        case Row_Power:
            return displayIsShown(DisplayItem_BatteryPower);
        case Row_Cores:
            return displayIsShown(DisplayItem_Cores);
        default:
            return true;
    }
}

s32 BaseMenuGui::getRowY(int row)
{
    s32 y = FirstRowY;
    for(int above = 0; above < row; above++)
    {
        y += isRowShown(above) ? RowHeight : 0;
    }
    return row >= Row_Board ? y + GroupGap : y;
}

u16 BaseMenuGui::getHeaderHeight()
{
    return static_cast<u16>(getRowY(Row_EnumMax) - RowHeight + CardPadding + HeaderPadding);
}

tsl::elm::ListItem* BaseMenuGui::addPageItem(const char* name, std::function<void()> open)
{
    tsl::elm::ListItem* listItem = new tsl::elm::ListItem(name, ult::DROPDOWN_SYMBOL);
    listItem->setClickListener([this, listItem, open](u64 keys) {
        if((keys & HidNpadButton_A) == HidNpadButton_A && this->status)
        {
            tsl::shiftItemFocus(listItem);
            open();
            return true;
        }

        return false;
    });
    this->listElement->addItem(listItem);
    return listItem;
}

void BaseMenuGui::confirmReset(tsl::elm::Element* element)
{
    triggerRumbleClick.store(true, std::memory_order_release);
    triggerSettingsSound.store(true, std::memory_order_release);
    element->triggerClickAnimation();
}

void BaseMenuGui::addResettableItem(tsl::elm::ListItem* listItem, std::function<void()> open, std::function<void()> reset, u16 height)
{
    listItem->setClickListener([listItem, open, reset](u64 keys) {
        if((keys & HidNpadButton_A) == HidNpadButton_A)
        {
            tsl::shiftItemFocus(listItem);
            open();
            return true;
        }
        else if((keys & HidNpadButton_Y) == HidNpadButton_Y)
        {
            reset();
            confirmReset(listItem);
            return true;
        }
        return false;
    });
    this->listElement->addItem(listItem, height);
}

void BaseMenuGui::preDraw(tsl::gfx::Renderer* renderer)
{
    BaseGui::preDraw(renderer);
    if(!this->status) [[unlikely]]
    {
        return;
    }

    const auto getWidth = [renderer](const char* text) -> s32 {
        return renderer->getTextDimensions(text, false, SMALL_TEXT_SIZE).first;
    };
    const auto drawLabel = [renderer](const char* text, s32 x, s32 y) {
        renderer->drawString(text, false, x, y, SMALL_TEXT_SIZE, tsl::sectionTextColor);
    };
    const auto drawCell = [renderer](const Cell& cell, s32 x, s32 y) {
        renderer->drawString(cell.text, false, x, y, SMALL_TEXT_SIZE, cell.color);
    };

    static const s32 profileWidth = getWidth("Official Charger");

    DrawCard(renderer, 69, 32);
    DrawCard(renderer, CardY, this->getHeaderHeight() - HeaderPadding - CardY);

    s32 y = 91;
    static const s32 applicationIdX = LabelX + getWidth("App ID") + 9;
    drawLabel("App ID", LabelX, y);
    drawCell(this->applicationIdCell, applicationIdX, y);

    if(!this->isLimited)
    {
        static const s32 profileLabelX = ProfileEndX - profileWidth - getWidth("Profile") - 9;
        drawLabel("Profile", profileLabelX, y);
    }
    drawCell(this->profileCell, ProfileEndX - (profileWidth + getWidth(this->profileCell.text)) / 2, y);

    for(int row = 0; row < Row_EnumMax; row++)
    {
        if(!isRowShown(row))
        {
            continue;
        }

        y = getRowY(row);
        for(int column = 0; column < 3; column++)
        {
            Cell& cell = this->cells[row][column];
            if(cell.label)
            {
                cell.labelWidth = cell.labelWidth ? cell.labelWidth : getWidth(cell.label);
                drawLabel(cell.label, column ? LabelEndX[column] - cell.labelWidth : LabelX, y);
            }
            drawCell(cell, ValueX[column], y);
        }
    }

    y = getRowY(Row_Cores);
    for(int core = 0; isRowShown(Row_Cores) && core < OUNCECLK_CORE_COUNT; core++)
    {
        const Cell& cell = this->coreCells[core];
        drawCell(cell, CoresX + core * CoreWidth - getWidth(cell.text), y);
    }
}

void BaseMenuGui::updateCells(const OunceClkSensors& sensors)
{
    const OunceClkStatus& s = *this->status;
    for(auto& row : this->cells)
    {
        for(Cell& cell : row)
        {
            cell = {};
            cell.color = tsl::infoTextColor;
        }
    }
    const auto addLabels = [this](Row row, const char* first, const char* second, const char* third) {
        this->cells[row][0].label = first;
        this->cells[row][1].label = second;
        this->cells[row][2].label = third;
    };

    this->applicationIdCell.color = tsl::infoTextColor;
    formatText(this->applicationIdCell.text, "%016" PRIX64, s.applicationId);

    this->isLimited = s.limit != OunceClkLimit_None && OUNCECLK_ENUM_VALID(OunceClkLimit, s.limit);
    const char* profile = ounceclkFormatProfile(static_cast<OunceClkProfile>(s.profile), true);
    this->profileCell.color = this->isLimited ? tsl::warningTextColor : tsl::infoTextColor;
    formatText(this->profileCell.text, "%s", this->isLimited ? ounceclkFormatLimit(static_cast<OunceClkLimit>(s.limit)) : (profile ? profile : "-"));

    addLabels(Row_Clocks, "CPU", "GPU", "MEM");
    for(int module = 0; module < OunceClkModule_EnumMax; module++)
    {
        formatHz(this->cells[Row_Clocks][module].text, s.freqs[module]);
    }
    const auto isOverrideTooHigh = [&s](OunceClkModule module) {
        const std::uint32_t maxMHz = ounceclkGetMaxMHz(static_cast<OunceClkProfile>(s.profile), module);
        return maxMHz && s.overrideFreqs[module] / 1000000 > maxMHz;
    };
    if((s.flags & OunceClkStatusFlag_Enabled) && (isOverrideTooHigh(OunceClkModule_GPU) || isOverrideTooHigh(OunceClkModule_MEM)))
    {
        this->cells[Row_Clocks][OunceClkModule_GPU].color = tsl::warningTextColor;
    }

    // The busiest game core
    const bool isRequestedShown = displayIsShown(DisplayItem_RequestedCpuClock);
    Cell& realCpuCell = this->cells[isRequestedShown ? Row_Real : Row_Clocks][OunceClkModule_CPU];
    if(!isRequestedShown)
    {
        int highestLoad = -1;
        for(int core = 0; core < OUNCECLK_GAME_CORE_COUNT; core++)
        {
            const std::uint8_t load = sensors.cpuLoad[core];
            highestLoad = load == OUNCECLK_LOAD_UNKNOWN ? highestLoad : std::max<int>(highestLoad, load);
        }
        formatPercent(this->cells[Row_Real][OunceClkModule_CPU].text, highestLoad < 0 ? OUNCECLK_LOAD_UNKNOWN : static_cast<std::uint8_t>(highestLoad));
    }
    formatHz(realCpuCell.text, s.realCpuHz);
    if(s.flags & OunceClkStatusFlag_CpuSlowed)
    {
        realCpuCell.color = tsl::warningTextColor;
    }
    formatPercent(this->cells[Row_Real][OunceClkModule_GPU].text, sensors.gpuLoad);

    const auto addTemperature = [this, &sensors](Row row, int column, const char* label, OunceClkThermalSensor sensor) {
        Cell& cell = this->cells[row][column];
        cell.label = label;
        const int temperature = sensors.temps[sensor];
        if(temperature == OUNCECLK_SENSOR_UNKNOWN || temperature < 0)
        {
            formatText(cell.text, "-");
            return;
        }
        formatText(cell.text, "%d.%d °C", temperature / 10, temperature % 10);
        cell.color = tsl::GradientColor(temperature * 0.1f);
    };
    addTemperature(Row_Temperatures, 0, nullptr, OunceClkThermalSensor_CPU);
    addTemperature(Row_Temperatures, 1, nullptr, OunceClkThermalSensor_GPU);
    const bool isHigher = !displayIsShown(DisplayItem_Voltages);
    addTemperature(isHigher ? Row_Real : Row_Temperatures, 2, "SOC0", OunceClkThermalSensor_SOC0);
    addTemperature(isHigher ? Row_Temperatures : Row_Others, 2, "SOC1", OunceClkThermalSensor_SOC1);
    addTemperature(Row_Board, 0, "SOC", OunceClkThermalSensor_SOC);
    addTemperature(Row_Board, 1, "PCB", OunceClkThermalSensor_PCB);
    addTemperature(Row_Board, 2, "Skin", OunceClkThermalSensor_Skin);

    if(displayIsShown(DisplayItem_Voltages))
    {
        formatMv(this->cells[Row_Real][OunceClkModule_MEM].text, sensors.voltages[OunceClkVoltage_VDD2], true);
        formatMv(this->cells[Row_Voltages][OunceClkModule_CPU].text, sensors.voltages[OunceClkVoltage_CPU]);
        formatMv(this->cells[Row_Voltages][OunceClkModule_GPU].text, sensors.voltages[OunceClkVoltage_GPU]);
        formatMv(this->cells[Row_Voltages][OunceClkModule_MEM].text, sensors.voltages[OunceClkVoltage_VDDQ]);
        formatMv(this->cells[Row_Others][0].text, sensors.voltages[OunceClkVoltage_SOC]);
        this->cells[Row_Others][0].label = isRowShown(Row_Board) ? nullptr : "SOC";
    }
    if(displayIsShown(DisplayItem_Fan))
    {
        Cell& fanCell = this->cells[Row_Others][1];
        fanCell.label = "Fan";
        if(displayIsShown(DisplayItem_FanRpm))
        {
            formatText(fanCell.text, sensors.fanRpm == OUNCECLK_FAN_RPM_UNKNOWN ? "-" : "%u RPM", sensors.fanRpm);
        }
        else
        {
            formatPercent(fanCell.text, sensors.fan);
        }
    }

    addLabels(Row_Power, "Battery Power", "Now", "Avg");
    formatText(this->cells[Row_Power][1].text, "%" PRId32 " mW", sensors.power[OunceClkPowerSensor_Now]);
    formatText(this->cells[Row_Power][2].text, "%" PRId32 " mW", sensors.power[OunceClkPowerSensor_Avg]);

    addLabels(Row_Cores, "Cores", nullptr, nullptr);
    for(int core = 0; core < OUNCECLK_CORE_COUNT; core++)
    {
        this->coreCells[core].color = core < OUNCECLK_GAME_CORE_COUNT ? tsl::infoTextColor : tsl::sectionTextColor;
        formatPercent(this->coreCells[core].text, sensors.cpuLoad[core]);
    }
}

void BaseMenuGui::refresh()
{
    const std::uint64_t ticks = armGetSystemTick();
    if(armTicksToNs(ticks - this->lastStatusUpdate) <= RefreshIntervalNs) [[likely]]
    {
        return;
    }
    this->lastStatusUpdate = ticks;

    OunceClkStatus newStatus;
    Result rc = ounceclkIpcGetStatus(&newStatus);
    if(R_FAILED(rc)) [[unlikely]]
    {
        FatalGui::openWithResultCode("ounceclkIpcGetStatus", rc);
        return;
    }

    OunceClkSensors sensors;
    rc = ounceclkIpcGetSensors(&sensors);
    if(R_FAILED(rc)) [[unlikely]]
    {
        FatalGui::openWithResultCode("ounceclkIpcGetSensors", rc);
        return;
    }

    this->status = newStatus;
    this->updateCells(sensors);
}

tsl::elm::Element* BaseMenuGui::baseUI()
{
    auto* list = new BaseList();
    this->listElement = list;
    this->listUI();

    return list;
}
