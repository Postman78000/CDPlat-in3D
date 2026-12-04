#pragma once

// Réglages d'apparence lus une fois dans un JSON du pack et relus si le service partagé change
// (rechargement, tests). `read(document, value, errors)` remplit `value` ; les erreurs vont sur la
// sortie d'erreur : le pack est vérifié à l'ouverture, cela ne doit pas arriver.

#include "plugins/common/ui_pack/ui_pack.h"

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace cdpack {

template <class T, class Read>
const T& cachedStyle(const char* path, Read read) {
    static std::mutex mutex;
    static const UiResources* owner = nullptr;
    static bool loaded = false;
    static T value;
    const std::shared_ptr<UiResources> resources = sharedResources();
    std::lock_guard<std::mutex> lock(mutex);
    if (!loaded || owner != resources.get()) {
        loaded = true;
        owner = resources.get();
        value = T();
        std::vector<std::string> errors;
        nlohmann::json document;
        std::string error;
        if (resources && resources->json(path, document, error)) {
            read(document, value, errors);
        } else {
            errors.push_back(error.empty() ? std::string(path) + " : pack d'interface indisponible" : error);
        }
        for (const std::string& line : errors) {
            std::fprintf(stderr, "[interface] %s\n", line.c_str());
        }
    }
    return value;
}

} // namespace cdpack
