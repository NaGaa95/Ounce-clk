#include "choice_gui.h"

ChoiceGui::ChoiceGui(const std::string& title, const std::string& subtitle, const std::vector<Choice>& choices, std::uint32_t chosen, ChoiceListener listener)
{
    this->title = title;
    this->subtitle = subtitle;
    this->choices = choices;
    this->chosen = chosen;
    this->listener = listener;
}

void ChoiceGui::update()
{
    if(this->isDone)
    {
        tsl::goBack();
        return;
    }
    BaseMenuGui::update();
}

void ChoiceGui::listUI()
{
    tsl::elm::CategoryHeader* header = new tsl::elm::CategoryHeader(this->title);
    header->setValue(this->subtitle, tsl::sectionTextColor);
    this->listElement->addItem(header);

    for(const Choice& choice : this->choices)
    {
        tsl::elm::ListItem* listItem = new tsl::elm::ListItem(choice.name, "", true);
        listItem->setValue(choice.value == this->chosen ? ult::CHECKMARK_SYMBOL : "");
        listItem->setRadioSelector();
        listItem->setClickListener([this, value = choice.value](u64 keys) {
            if((keys & HidNpadButton_A) == HidNpadButton_A)
            {
                this->listener(value);
                this->isDone = true;
                return true;
            }

            return false;
        });
        this->listElement->addItem(listItem);
    }
    this->listElement->jumpToItem("", ult::CHECKMARK_SYMBOL);
}
