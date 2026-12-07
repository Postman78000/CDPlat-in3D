#pragma once

// Volume du système simulé : les tests ne touchent pas à celui de la machine

#include "core/system_volume.h"

struct FakeSystemVolume : cdp::ISystemVolume {
    State current{30, 1};
    State state() const override { return current; }
    void setLevel(int level) override { current = {level, current.revision + 1}; }
    void external(int level) { setLevel(level); }   // réglage fait hors du programme
};
