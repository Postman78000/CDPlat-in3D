#include "entrees.h"

#ifdef __linux__

#include <linux/input.h>

#include <algorithm>
#include <cstring>

namespace cdpstyle {

InputDecoder::InputDecoder(int width, int height, bool azerty) : width_(width), height_(height), panelWidth_(width), panelHeight_(height), azerty_(azerty) {
    pointer_.x = static_cast<float>(width / 2);
    pointer_.y = static_cast<float>(height / 2);
}

void InputDecoder::rotate(int degrees) {
    rotation_ = degrees;
    const bool turned = degrees == 90 || degrees == 270;
    width_ = turned ? panelHeight_ : panelWidth_;
    height_ = turned ? panelWidth_ : panelHeight_;
    pointer_.x = static_cast<float>(width_ / 2);
    pointer_.y = static_cast<float>(height_ / 2);
}

std::string InputDecoder::keyName(int code) const {
    switch (code) {
        case KEY_SPACE:        return " ";
        case KEY_ENTER:
        case KEY_KPENTER:
        case KEY_OK:
        case KEY_SELECT:       return "Enter";
        case KEY_ESC:
        case KEY_BACK:
        case KEY_EXIT:         return "Escape";
        case KEY_BACKSPACE:    return "Backspace";
        case KEY_TAB:          return "Tab";
        case KEY_UP:           return "ArrowUp";
        case KEY_DOWN:         return "ArrowDown";
        case KEY_LEFT:         return "ArrowLeft";
        case KEY_RIGHT:        return "ArrowRight";
        case KEY_PLAY:
        case KEY_PAUSE:
        case KEY_PLAYPAUSE:    return "MediaPlayPause";
        case KEY_NEXTSONG:     return "MediaTrackNext";
        case KEY_PREVIOUSSONG: return "MediaTrackPrevious";
        case KEY_STOPCD:       return "MediaStop";
        case KEY_KPPLUS:       return "+";
        case KEY_KPMINUS:
        case KEY_MINUS:        return azerty_ && code == KEY_MINUS ? std::string() : "-";
        case KEY_EQUAL:        return "+";
        default:               break;
    }
    // Chiffres : rangée du haut (sans Maj en AZERTY, comme attendu par les appareils) et pavé
    static const int digits[] = {KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9};
    static const int keypad[] = {KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4,
                                 KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9};
    for (int i = 0; i < 10; ++i) {
        if (code == digits[i] || code == keypad[i] || code == KEY_NUMERIC_0 + i) {
            return std::string(1, static_cast<char>('0' + i));
        }
    }
    // Lettres, rangée par rangée : les codes désignent des emplacements, pas des caractères
    struct Row { int first; const char* qwerty; const char* azerty; };
    static const Row rows[] = {{KEY_Q, "qwertyuiop", "azertyuiop"},
                               {KEY_A, "asdfghjkl;", "qsdfghjklm"},
                               {KEY_Z, "zxcvbnm", "wxcvbn,"}};
    for (const Row& row : rows) {
        const char* letters = azerty_ ? row.azerty : row.qwerty;
        const int index = code - row.first;
        if (index >= 0 && index < static_cast<int>(std::strlen(letters))) {
            return std::string(1, letters[index]);
        }
    }
    return {};
}

void InputDecoder::event(InputDevice& d, int type, int code, int value, std::vector<Input>& out) {
    if (type == EV_ABS && d.touch) {
        if (code == ABS_MT_SLOT) {
            d.slot = value;
        } else if (d.slot != 0) {
            // Un deuxième doigt ne déplace pas le contact
        } else if (code == ABS_X || code == ABS_MT_POSITION_X) {
            d.x = value;
            d.moved = true;
        } else if (code == ABS_Y || code == ABS_MT_POSITION_Y) {
            d.y = value;
            d.moved = true;
        } else if (code == ABS_MT_TRACKING_ID) {
            d.down = value >= 0;
        }
    } else if (type == EV_KEY && (code == BTN_TOUCH || code == BTN_LEFT)) {
        d.down = value != 0;
    } else if (type == EV_KEY) {
        if (code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL) {
            ctrl_ = value != 0;
        } else if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) {
            shift_ = value != 0;
        } else if (value != 0) {
            const std::string name = keyName(code);
            if (!name.empty()) {
                out.push_back({Input::Type::Key, 0, 0, 0, name, ctrl_, shift_, value == 2});
            }
        }
    } else if (type == EV_REL && d.mouse) {
        if (code == REL_X || code == REL_Y) {
            float& axis = code == REL_X ? pointer_.x : pointer_.y;
            const int limit = code == REL_X ? width_ : height_;
            axis = std::clamp(axis + static_cast<float>(value), 0.0f, static_cast<float>(limit - 1));
            pointer_.moved = true;
            d.moved = true;
        } else if (code == REL_WHEEL && value != 0) {
            out.push_back({Input::Type::Wheel, pointer_.x, pointer_.y, value > 0 ? 1 : -1});
        }
    } else if (type == EV_SYN && code == SYN_REPORT) {
        Input in;
        if (d.down && !d.wasDown) {
            in.type = Input::Type::Down;
        } else if (!d.down && d.wasDown) {
            in.type = Input::Type::Up;
        } else if (d.moved && d.down) {
            in.type = Input::Type::Move;
        } else {
            d.moved = false;
            return;
        }
        if (d.touch) {
            // La dalle donne une place sur l'écran physique
            const float u = static_cast<float>(d.x - d.minX) / static_cast<float>(d.maxX - d.minX);
            const float v = static_cast<float>(d.y - d.minY) / static_cast<float>(d.maxY - d.minY);
            const float across = rotation_ == 90 ? v : rotation_ == 180 ? 1 - u : rotation_ == 270 ? 1 - v : u;
            const float down = rotation_ == 90 ? 1 - u : rotation_ == 180 ? 1 - v : rotation_ == 270 ? u : v;
            in.x = across * static_cast<float>(width_);
            in.y = down * static_cast<float>(height_);
        } else {
            in.x = pointer_.x;
            in.y = pointer_.y;
        }
        out.push_back(in);
        d.wasDown = d.down;
        d.moved = false;
    }
}

} // namespace cdpstyle

#endif
