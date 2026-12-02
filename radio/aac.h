#pragma once

// Décodeurs AAC de la bibliothèque commune (cdp_aac), sous leurs noms dans le
// tuner

#include "plugins/common/aac/aac_chain.h"

namespace webradio {

using cdpaac::AacConfig;
using cdpaac::AacDecoderChain;
using cdpaac::AacFraming;
using cdpaac::AacOptions;
using cdpaac::AacProbe;
using cdpaac::AacProfile;
using cdpaac::IAacDecoder;
using cdpaac::PcmBlock;
using cdpaac::adtsFromRaw;
using cdpaac::defaultAacOrder;
using cdpaac::makeAacDecoder;
using cdpaac::parseAdtsHeader;
using cdpaac::kAacLc;
using cdpaac::kHeAac;
using cdpaac::kHeAacV2;

} // namespace webradio
