#pragma once

#include <functional>
#include <string>
#include <vector>

#include "base_menu_gui.h"

struct Choice
{
    std::uint32_t value;
    std::string name;
};
using ChoiceListener = std::function<void(std::uint32_t value)>;

class ChoiceGui : public BaseMenuGui
{
    public:
        ChoiceGui(const std::string& title, const std::string& subtitle, const std::vector<Choice>& choices, std::uint32_t chosen, ChoiceListener listener);
        void listUI() override;
        void update() override;

    protected:
        std::string title;
        std::string subtitle;
        std::vector<Choice> choices;
        std::uint32_t chosen;
        ChoiceListener listener;
        bool isDone = false; // tsl::goBack() is ignored during a tap
};
