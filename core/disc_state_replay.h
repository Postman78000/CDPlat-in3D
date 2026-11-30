#pragma once

// Dernier état connu du disque. Une interface peut se mettre à l'écoute après
// l'ouverture du disque (chargement plus lent que le moteur, ou repli d'une
// interface sur une autre) : elle doit alors recevoir ce qu'elle a manqué.
// Non protégée : l'appelant sérialise record() et replay().

#include "plugin_interface.h"

#include <functional>
#include <memory>

namespace cdp {

class DiscStateReplay {
public:
    void record(const PlayerEvent& event) {
        switch (event.type) {
            case PlayerEvent::CD_INSERTED:
                inserted_ = std::make_unique<PlayerEvent>(event);
                metadata_.reset();
                status_.reset();
                break;
            case PlayerEvent::CD_METADATA:
                metadata_ = std::make_unique<PlayerEvent>(event);
                status_.reset();
                break;
            case PlayerEvent::CD_LOOKUP_STATUS:
                status_ = std::make_unique<PlayerEvent>(event);
                break;
            case PlayerEvent::CD_EJECTED:
                inserted_.reset();
                metadata_.reset();
                status_.reset();
                break;
            default:
                break;
        }
    }

    // Dans l'ordre d'origine : disque, puis fiche ou état de la recherche
    void replay(const std::function<void(const PlayerEvent&)>& callback) const {
        if (!callback) {
            return;
        }
        for (const auto* event : {&inserted_, &metadata_, &status_}) {
            if (*event) {
                callback(**event);
            }
        }
    }

private:
    std::unique_ptr<PlayerEvent> inserted_, metadata_, status_;
};

} // namespace cdp
