#pragma once

namespace cdp3d {

// Position du tiroir et du CD à un instant donné (voir player_sequence.h)
struct CdTrayPose {
    float slide{0};            // 0 : fermé ; 1 : sorti
    float discLanding{0};      // 0 : au départ, au-dessus ; 1 : posé
    bool discVisible{false};
    bool discPrinted{false};   // pochette prête au départ du disque
    bool closed() const { return slide <= 0; }
};

} // namespace cdp3d
