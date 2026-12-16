#pragma once

// Tuner de radio Internet <-> contrat

#include "radio/ui/radio_ui_controller.h"
#include "radio/ui/radio_view.h"
#include "style/contrat/contract.h"

#include <vector>

namespace cdpstyle {

ScreenState radioState(const webradio::RadioView& view);

std::vector<webradio::RadioInput> radioInputs(const Command& command, const ScreenState& state);

} // namespace cdpstyle
