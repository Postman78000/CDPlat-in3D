#pragma once

// Lecteur USB <-> contrat

#include "style/contrat/contract.h"
#include "usb/ui/usb_input.h"
#include "usb/ui/usb_view.h"

#include <vector>

namespace cdpstyle {

ScreenState usbState(const cdpusb::UsbView& view);

std::vector<cdpusb::UsbInput> usbInputs(const Command& command, const ScreenState& state);

} // namespace cdpstyle
