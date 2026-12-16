#pragma once

// Outils communs aux trois adaptateurs

#include "style/contrat/contract.h"

#include <string>
#include <vector>

namespace cdpstyle {

struct ButtonName {
    const char* command;    // nom du contrat
    const char* button;     // nom de la touche dans l'appareil
};

inline std::string twoDigits(int number) {
    return (number < 10 ? "0" : "") + std::to_string(number);
}

template <class Names>
const char* buttonFor(const Names& names, const std::string& command) {
    for (const ButtonName& name : names) {
        if (command == name.command) {
            return name.button;
        }
    }
    return nullptr;
}

// Appui, relâchement ou abandon d'une touche, selon la phase de la commande
template <class Input>
std::vector<Input> touch(const std::string& button, Phase phase, int index = 0) {
    std::vector<Input> inputs;
    auto add = [&](typename Input::Type type) {
        Input input;
        input.type = type;
        input.text = button;
        input.index = index;
        inputs.push_back(input);
    };
    if (phase == Phase::Press || phase == Phase::Tap) {
        add(Input::Type::PointerDown);
    }
    if (phase == Phase::Release || phase == Phase::Tap) {
        add(Input::Type::PointerUp);
    }
    if (phase == Phase::Cancel) {
        add(Input::Type::PointerCancel);
    }
    return inputs;
}

template <class Input>
Input makeInput(typename Input::Type type, const std::string& text = {}, int index = 0) {
    Input input;
    input.type = type;
    input.text = text;
    input.index = index;
    return input;
}

} // namespace cdpstyle
