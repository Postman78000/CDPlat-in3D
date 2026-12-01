#pragma once

// Mise en page réelle du projet, lue par les tests de l'interface 3D

#include "../plugins/player_champagne_gles/core/scene_config.h"

#include <fstream>
#include <sstream>

inline std::string readResources() {
    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}
