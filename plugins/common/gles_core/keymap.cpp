#include "keymap.h"

namespace cdp3d {

std::string keyName(SDL_Keycode key) {
    switch (key) {
        case SDLK_SPACE:                return " ";
        case SDLK_RETURN:
        case SDLK_KP_ENTER:             return "Enter";
        case SDLK_ESCAPE:               return "Escape";
        case SDLK_BACKSPACE:            return "Backspace";
        case SDLK_TAB:                  return "Tab";
        case SDLK_KP_PLUS:              return "+";
        case SDLK_KP_MINUS:             return "-";
        case SDLK_UP:                   return "ArrowUp";
        case SDLK_DOWN:                 return "ArrowDown";
        case SDLK_LEFT:                 return "ArrowLeft";
        case SDLK_RIGHT:                return "ArrowRight";
        case SDLK_MEDIA_PLAY:
        case SDLK_MEDIA_PAUSE:
        case SDLK_MEDIA_PLAY_PAUSE:     return "MediaPlayPause";
        case SDLK_MEDIA_NEXT_TRACK:     return "MediaTrackNext";
        case SDLK_MEDIA_PREVIOUS_TRACK: return "MediaTrackPrevious";
        case SDLK_MEDIA_STOP:           return "MediaStop";
        default:                        break;
    }
    // Les codes des caractères imprimables sont leurs valeurs ASCII
    if (key > 0x20 && key < 0x7f) {
        return std::string(1, static_cast<char>(key));
    }
    return std::string();
}

} // namespace cdp3d
