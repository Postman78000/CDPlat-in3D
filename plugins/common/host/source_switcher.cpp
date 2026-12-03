#include "source_switcher.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <stdexcept>
#include <system_error>

namespace cdphost {

SourceSwitcher::SourceSwitcher(std::vector<IAppliance*> appliances,
                               std::filesystem::path stateFile, const std::string& requested)
    : appliances_(std::move(appliances)), stateFile_(std::move(stateFile)) {
    if (appliances_.empty()) {
        throw std::invalid_argument("aucun appareil");
    }
    // Démarrage toujours sur le premier appareil (le lecteur de CD) : la dernière source
    // utilisée n'est plus restaurée. Seule l'option --source / CDPLAT_IN3D_SOURCE la change.
    for (const std::string& name : {requested}) {
        for (size_t i = 0; i < appliances_.size(); ++i) {
            if (appliances_[i]->id() == name) {
                active_ = i;
            }
        }
    }
}

IAppliance* SourceSwitcher::other() const {
    return appliances_.size() > 1 ? appliances_[(active_ + 1) % appliances_.size()] : nullptr;
}

bool SourceSwitcher::requestSwitch() {
    IAppliance* next = other();
    return next && requestSwitch(next->id());
}

bool SourceSwitcher::requestSwitch(const std::string& target) {
    size_t index = appliances_.size();
    for (size_t i = 0; i < appliances_.size(); ++i) {
        if (appliances_[i]->id() == target) {
            index = i;
        }
    }
    if (index == appliances_.size() || index == active_ || switching_ || !active().isOn()) {
        return false;
    }
    leaving_ = &active();
    // La sortie audio est libérée avant que l'autre ne l'ouvre
    leaving_->deactivate();
    active_ = index;
    switching_ = true;
    save();
    if (active().startsBeforeAnimation()) {
        active().activate();
    }
    return true;
}

bool SourceSwitcher::select(const std::string& target) {
    size_t index = appliances_.size();
    for (size_t i = 0; i < appliances_.size(); ++i) {
        if (appliances_[i]->id() == target) {
            index = i;
        }
    }
    if (index == appliances_.size() || index == active_ || switching_ || active().isOn()) {
        return false;
    }
    active_ = index;
    save();
    return true;
}

void SourceSwitcher::finishSwitch() {
    if (!switching_) {
        return;
    }
    switching_ = false;
    leaving_ = nullptr;
    if (!active().startsBeforeAnimation()) {
        active().activate();
    }
}

void SourceSwitcher::save() const {
    if (stateFile_.empty()) {
        return;
    }
    std::error_code code;
    std::filesystem::create_directories(stateFile_.parent_path(), code);
    std::filesystem::path temporary = stateFile_;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << nlohmann::json{{"source", active().id()}}.dump();
        if (!out) {
            return;
        }
    }
    std::filesystem::rename(temporary, stateFile_, code);
}

} // namespace cdphost
