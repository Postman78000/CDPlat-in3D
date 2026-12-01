#pragma once

#include <SDL3/SDL_keycode.h>

#include <string>

namespace cdp3d {

// Nom de touche au format KeyboardEvent.key, attendu par UiController.
// Chaîne vide : touche sans intérêt pour l'interface.
std::string keyName(SDL_Keycode key);

} // namespace cdp3d
