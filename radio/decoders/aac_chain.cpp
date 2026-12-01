#include "aac_chain.h"

#include <algorithm>

namespace webradio {

AacDecoderChain::AacDecoderChain(std::vector<std::string> order, Factory factory)
    : factory_(std::move(factory)) {
    if (order.empty()) {
        order = defaultAacOrder();
    }
    for (const std::string& name : order) {
        const bool seen = std::any_of(entries_.begin(), entries_.end(),
                                      [&](const Entry& e) { return e.name == name; });
        if (!seen && factory_(name)) {
            entries_.push_back({name, false, false, {}});
        }
    }
    // Une liste entièrement inconnue ne doit pas priver l'utilisateur d'AAC
    if (entries_.empty()) {
        for (const std::string& name : defaultAacOrder()) {
            if (factory_(name)) {
                entries_.push_back({name, false, false, {}});
            }
        }
    }
}

AacDecoderChain AacDecoderChain::system(std::vector<std::string> order,
                                        const AacOptions& options) {
    return AacDecoderChain(std::move(order), [options](const std::string& name) {
        return makeAacDecoder(name, options);
    });
}

const AacProbe& AacDecoderChain::probe(Entry& entry) {
    if (!entry.probed) {
        const std::unique_ptr<IAacDecoder> decoder = factory_(entry.name);
        entry.probe = decoder ? decoder->probe() : AacProbe{};
        entry.probed = true;
    }
    return entry.probe;
}

void AacDecoderChain::exclude(const std::string& name) {
    for (Entry& entry : entries_) {
        if (entry.name == name) {
            entry.excluded = true;
        }
    }
}

AacDecoderChain::Choice AacDecoderChain::open(const AacConfig& config, AacProfile profile) {
    const int family = profile == kAacLc ? 0 : 1;
    // Deux passes : les décodeurs complets, puis ceux limités à l'AAC-LC
    std::vector<std::pair<Entry*, bool>> candidates;
    for (Entry& entry : entries_) {
        if (entry.name == chosen_[family] && !entry.excluded && probe(entry).available) {
            candidates.push_back({&entry, (probe(entry).profiles & profile) == 0});
        }
    }
    for (const bool partial : {false, true}) {
        for (Entry& entry : entries_) {
            if (entry.excluded || entry.name == chosen_[family]) {
                continue;
            }
            const AacProbe& found = probe(entry);
            const bool complete = (found.profiles & profile) != 0;
            if (found.available && complete != partial &&
                (complete || (found.profiles & kAacLc) != 0)) {
                candidates.push_back({&entry, partial});
            }
        }
    }
    for (const auto& [entry, partial] : candidates) {
        if (entry->excluded) {
            continue;
        }
        std::unique_ptr<IAacDecoder> decoder = factory_(entry->name);
        std::string error;
        if (decoder && decoder->probe().available && decoder->open(config, error)) {
            chosen_[family] = entry->name;
            return {std::move(decoder), partial};
        }
        entry->excluded = true;
    }
    return {};
}

std::vector<AacDecoderChain::Report> AacDecoderChain::report() {
    std::vector<Report> out;
    for (Entry& entry : entries_) {
        out.push_back({entry.name, probe(entry), entry.excluded});
    }
    return out;
}

} // namespace webradio
