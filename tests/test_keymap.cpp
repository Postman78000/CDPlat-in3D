// Touches SDL -> noms KeyboardEvent.key attendus par UiController::handleKey
#include "test_check.h"

#include "../plugins/common/gles_core/keymap.h"

using cdp3d::keyName;

int main() {
    CHECK(keyName(SDLK_SPACE) == " ");
    CHECK(keyName(SDLK_RETURN) == "Enter" && keyName(SDLK_KP_ENTER) == "Enter");
    CHECK(keyName(SDLK_ESCAPE) == "Escape");
    CHECK(keyName(SDLK_UP) == "ArrowUp" && keyName(SDLK_DOWN) == "ArrowDown");
    CHECK(keyName(SDLK_LEFT) == "ArrowLeft" && keyName(SDLK_RIGHT) == "ArrowRight");
    CHECK(keyName(SDLK_MEDIA_PLAY_PAUSE) == "MediaPlayPause");
    CHECK(keyName(SDLK_MEDIA_PLAY) == "MediaPlayPause");
    CHECK(keyName(SDLK_MEDIA_NEXT_TRACK) == "MediaTrackNext");
    CHECK(keyName(SDLK_MEDIA_PREVIOUS_TRACK) == "MediaTrackPrevious");
    CHECK(keyName(SDLK_MEDIA_STOP) == "MediaStop");
    CHECK(keyName(SDLK_Q) == "q" && keyName(SDLK_E) == "e" && keyName(SDLK_F) == "f");
    CHECK(keyName(static_cast<SDL_Keycode>('F')) == "F");
    CHECK(keyName(SDLK_7) == "7");
    CHECK(keyName(SDLK_TAB) == "Tab");
    CHECK(keyName(SDLK_KP_PLUS) == "+" && keyName(SDLK_KP_MINUS) == "-");
    CHECK(keyName(SDLK_LSHIFT).empty() && keyName(SDLK_F1).empty());
    CHECK(keyName(SDLK_DELETE).empty() && keyName(SDLK_UNKNOWN).empty());
    return TEST_RESULT();
}
