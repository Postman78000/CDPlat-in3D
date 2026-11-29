#pragma once

#include <vector>

// Source de niveaux pour un égaliseur. Le coeur ne dépend d'aucun plugin.
struct AudioStream {
    virtual ~AudioStream() = default;

    // Niveaux audio de toutes les colonnes
    virtual std::vector<int> getLevels() = 0;
};
