#include "update_gui.h"

#include <algorithm>
#include "../../updater.h"

namespace
{
    constexpr const char* OverlayPath = "sdmc:/switch/.overlays/Ounce-clk.ovl";

    constexpr s32 PageHeight = 310;
    constexpr s32 BarHeight = 6;
    constexpr s32 NotesY = 95;
    constexpr s32 NotesFontSize = 15;
    constexpr s32 NotesLineHeight = 21;
    constexpr std::size_t MaxNotesLines = (PageHeight - NotesY) / NotesLineHeight;

    // Without the Markdown
    std::vector<std::string> getNotes(s32 width)
    {
        const std::string text = Updater::GetNotes();
        std::vector<std::string> lines;
        for(std::size_t start = 0; start < text.size() && lines.size() < MaxNotesLines;)
        {
            const std::size_t end = std::min(text.find('\n', start), text.size());
            std::string line = text.substr(start, end - start);
            start = end + 1;

            line.erase(0, line.find_first_not_of("# "));
            if(line.starts_with("- ") || line.starts_with("* "))
            {
                line.replace(0, 1, "\u2022");
            }
            std::erase_if(line, [](char c) { return c == '\r' || c == '*' || c == '`'; });

            const std::vector<std::string> wrapped = tsl::wrapText(line, width, "auto", false, "", 0, NotesFontSize);
            lines.insert(lines.end(), wrapped.begin(), wrapped.end());
        }
        lines.resize(std::min(lines.size(), MaxNotesLines));
        return lines;
    }
}

void UpdateGui::listUI()
{
    tsl::elm::CategoryHeader* header = new tsl::elm::CategoryHeader("Update");
    header->setValue(std::string(TARGET_VERSION) + " \u2192 " + Updater::GetVersion(), tsl::sectionTextColor);
    this->listElement->addItem(header);
    this->listElement->addItem(new tsl::elm::CustomDrawer([this](tsl::gfx::Renderer* renderer, s32 x, s32 y, s32 width, s32) {
        this->drawPage(renderer, x + 12, y, width - 24);
    }), PageHeight);
    Updater::Install();
}

void UpdateGui::drawPage(tsl::gfx::Renderer* renderer, s32 x, s32 y, s32 width)
{
    const auto drawText = [&](const std::string& title, const char* text, tsl::Color color) {
        renderer->drawString(title, false, x, y + 40, 23, tsl::defaultTextColor);
        renderer->drawString(text, false, x, y + 70, 18, color);
    };
    const auto drawProgress = [&](const std::string& title, int percent) {
        drawText(title, "", tsl::defaultTextColor);
        renderer->drawRect(x, y + 60, width, BarHeight, tsl::gfx::Renderer::a(tsl::trackBarEmptyColor));
        renderer->drawRect(x, y + 60, width * percent / 100, BarHeight, tsl::gfx::Renderer::a(tsl::onTextColor));
    };

    const int percent = Updater::GetPercent();
    switch(Updater::GetState())
    {
        case Updater::State::Downloading:
            drawProgress("Downloading " + std::to_string(percent) + "%", percent);
            break;
        case Updater::State::Installing:
            drawProgress("Installing", 100);
            break;
        case Updater::State::Installed:
            drawText("Installed", "Press A to open the new version.", tsl::sectionTextColor);
            break;
        case Updater::State::ReloadNeeded:
            drawText("Installed", "Reload kaiHEN to use the new version.", tsl::warningTextColor);
            break;
        case Updater::State::Failed:
            drawText("The update failed", "Please try again later.", tsl::warningTextColor);
            break;
        default:
            break;
    }

    if(this->notes.empty())
    {
        this->notes = getNotes(width);
    }
    s32 lineY = y + NotesY + NotesFontSize;
    for(const std::string& line : this->notes)
    {
        renderer->drawString(line, false, x, lineY, NotesFontSize, tsl::sectionTextColor);
        lineY += NotesLineHeight;
    }
}

void UpdateGui::refresh()
{
    // Then the plugin restarts
    const Updater::State state = Updater::GetState();
    if(state == Updater::State::Downloading || state == Updater::State::Failed)
    {
        BaseMenuGui::refresh();
    }
}

void UpdateGui::update()
{
    BaseMenuGui::update();
    if(Updater::GetState() == Updater::State::Available) // Cancelled or failed
    {
        tsl::goBack();
    }
}

bool UpdateGui::handleInput(u64 keysDown, u64 keysHeld, const HidTouchState& touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight)
{
    if(!(keysDown & (HidNpadButton_A | HidNpadButton_B)))
    {
        return false;
    }

    switch(Updater::GetState())
    {
        case Updater::State::Downloading:
        case Updater::State::Failed:
            if(keysDown & HidNpadButton_B)
            {
                Updater::Cancel();
            }
            break;
        case Updater::State::Installed:
            tsl::setNextOverlay(OverlayPath);
            tsl::Overlay::get()->close();
            break;
        case Updater::State::ReloadNeeded:
            tsl::Overlay::get()->close();
            break;
        default:
            break;
    }
    return true;
}
