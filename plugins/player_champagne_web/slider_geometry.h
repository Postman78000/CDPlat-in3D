#pragma once

// Cotes du curseur de volume du lecteur de CD (widget « volume_slider » de
// ressources.json) et loi entre la position de la poignée et le volume

#include <algorithm>
#include <cmath>

namespace cdpui {

struct SliderGeometry {
    float zoneX{926}, zoneY{48}, zoneW{56}, zoneH{96};
    float grooveX{951}, grooveY{58}, grooveW{6}, grooveH{76};
    float knobW{40}, knobH{16};
    // Touche muet voisine : la molette y règle aussi le volume
    float muteX{926}, muteY{144}, muteW{56}, muteH{18};
    bool present{false};

    float grooveCenterX() const { return grooveX + grooveW / 2; }
    float knobCenterY(int volume) const {
        return grooveY + grooveH * (1.0f - static_cast<float>(std::clamp(volume, 0, 100)) / 100.0f);
    }
    // Volume correspondant à un déplacement vertical de la poignée
    int volumeFromTravel(int startVolume, float deltaY) const {
        const float change = -deltaY / std::max(1.0f, grooveH) * 100.0f;
        return std::clamp(static_cast<int>(std::lround(static_cast<float>(startVolume) + change)), 0, 100);
    }
    bool inZone(float x, float y) const {
        return x >= zoneX && x < zoneX + zoneW && y >= zoneY && y < zoneY + zoneH;
    }
    bool inMute(float x, float y) const {
        return x >= muteX && x < muteX + muteW && y >= muteY && y < muteY + muteH;
    }
};

} // namespace cdpui
