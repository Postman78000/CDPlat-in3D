// Non-régression du format standard (cahier « Format compact et mode pile », non-régression) :
// empreintes des maillages produits avec les valeurs actuelles. Elles ne doivent pas changer
// quand la géométrie est paramétrée par un format de scène. Pour les relever :
//   CDP_PRINT_HASH=1 test_format_baseline
#include "test_check.h"

#include "../plugins/common/gles_core/geometry.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace cdp3d;

namespace {

// FNV-1a sur les valeurs arrondies au millième : indépendant des dernières décimales
uint64_t hashMesh(const MeshData& mesh) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](int64_t value) {
        for (int i = 0; i < 8; ++i) {
            h ^= static_cast<uint8_t>(value >> (8 * i));
            h *= 1099511628211ull;
        }
    };
    const auto q = [&mix](float v) { mix(static_cast<int64_t>(std::llround(v * 1000.0))); };
    mix(static_cast<int64_t>(mesh.vertices.size()));
    mix(static_cast<int64_t>(mesh.indices.size()));
    for (const Vertex& v : mesh.vertices) {
        q(v.position.x); q(v.position.y); q(v.position.z);
        q(v.normal.x); q(v.normal.y); q(v.normal.z);
        q(v.uv.x); q(v.uv.y);
    }
    for (const uint16_t i : mesh.indices) {
        mix(i);
    }
    return h;
}

void check(const char* name, const MeshData& mesh, uint64_t expected) {
    const uint64_t actual = hashMesh(mesh);
    if (std::getenv("CDP_PRINT_HASH")) {
        std::printf("    {\"%s\", 0x%016llxull},\n", name,
                    static_cast<unsigned long long>(actual));
        return;
    }
    if (actual != expected) {
        std::fprintf(stderr, "%s : empreinte 0x%016llx attendue 0x%016llx\n", name,
                     static_cast<unsigned long long>(actual),
                     static_cast<unsigned long long>(expected));
        ++g_testFailures;
    }
}

} // namespace

int main() {
    const std::vector<Opening> openings = {
        {{512, 150}, 600, 100, 8, 5, 2, false},
        {{300, 380}, 250, 250, 12, 6, 2, false},
        {{680, 380}, 600, 260, 12, 6, 2, true},
    };
    const PlateMeshes plate = piercedPlate(openings, 14, 3, 18, 5, 12);
    const MeshData none = piercedPlate({}, 14, 3, 18, 0, 12).face;
    const KnobMeshes knob = knobMeshes(40, 30, 24, 24);

    check("piercedPlate.face", plate.face, 0x8e105248eef4fe62ull);
    check("piercedPlate.lips", plate.lips, 0x88c782bddebc350dull);
    check("piercedPlate.sansOuverture", none, 0x7a01f8809bef65b1ull);
    check("buildPlayerBody", buildPlayerBody(14, 18, 120, 12), 0x1acf189566beb474ull);
    check("equalizerMesh", equalizerMesh({361, 310, 640, 138}, 14, 12), 0x17958065a4eb1cc4ull);
    check("extrudedPlate", extrudedPlate(123, 74, 10, 2, 14, -6, 7), 0x9256223af160027cull);
    check("knob.skirt", knob.skirt, 0x2410244fbc3105adull);
    check("knob.cap", knob.cap, 0x87cde1f083eed16full);
    check("screwHead", screwHead({20, 18}), 0xe784fa6e2d999c9dull);
    check("disc", disc(11, 2.5f, 24), 0xfc9b74a9cc73025eull);
    check("quad", quad(100, 50), 0x0dc518a4b246a68full);
    return TEST_RESULT();
}
