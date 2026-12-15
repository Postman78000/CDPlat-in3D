// Choix de la définition d'image d'après l'écran (issue #34) : arborescence factice, sans images.
// Exigences couvertes : #34 (définition, rapport et orientation tirés du mode réel de l'écran)
#include "test_check.h"

#include "definition_choice.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <tuple>
#include <utility>
#include <vector>

using namespace fb2d;
namespace fs = std::filesystem;

namespace {

void makeVariant(const fs::path& root, const std::string& finish, const std::string& shape, const std::string& name,
                 int w, int h) {
    const fs::path folder = root / "cd" / finish / shape / name;
    fs::create_directories(folder);
    std::ofstream(folder / "description.json")
        << "{\"definition\":{\"nom\":\"" << name << "\",\"largeur\":" << w << ",\"hauteur\":" << h << "}}";
}

std::string pick(const std::vector<Variant>& all, int w, int h, const std::string& orientation = "",
                 const std::string& resolution = "") {
    Request request;
    request.screenWidth = w;
    request.screenHeight = h;
    request.orientation = orientation;
    request.resolution = resolution;
    std::string why;
    const Variant* v = chooseVariant(all, request, why);
    CHECK(!why.empty());
    return v ? std::string(v->portrait ? "portrait" : "paysage") + "_" + v->ratio + "/" + v->definition : "aucune";
}

} // namespace

int main() {
    const fs::path root = fs::temp_directory_path() / "cdp_fb2d_choice_test";
    fs::remove_all(root);
    for (const char* shape : {"paysage_16x9", "portrait_16x9"}) {
        const bool portrait = shape[2] == 'r';   // « portrait »
        const auto size = [&](int w, int h) { return portrait ? std::make_pair(h, w) : std::make_pair(w, h); };
        for (const auto& d : {std::make_tuple("4k", 3840, 2160), std::make_tuple("2k5", 2560, 1440),
                              std::make_tuple("fhd", 1920, 1080), std::make_tuple("petit", 1024, 600)}) {
            const auto s = size(std::get<1>(d), std::get<2>(d));
            makeVariant(root, "champagne", shape, std::get<0>(d), s.first, s.second);
        }
    }
    for (const char* shape : {"paysage_4x3", "portrait_4x3"}) {
        const bool portrait = shape[2] == 'r';
        const auto size = [&](int w, int h) { return portrait ? std::make_pair(h, w) : std::make_pair(w, h); };
        for (const auto& d : {std::make_tuple("4k", 2880, 2160), std::make_tuple("2k5", 1920, 1440),
                              std::make_tuple("fhd", 1440, 1080), std::make_tuple("petit", 1024, 768)}) {
            const auto s = size(std::get<1>(d), std::get<2>(d));
            makeVariant(root, "champagne", shape, std::get<0>(d), s.first, s.second);
        }
    }
    makeVariant(root, "noir", "paysage_16x9", "petit", 1024, 600);
    std::ofstream(root / "cd" / "champagne" / "paysage_16x9" / "intrus.txt") << "pas une définition";
    fs::create_directories(root / "cd" / "champagne" / "paysage_16x9" / "vide");   // sans description.json

    const std::vector<Variant> all = findVariants(root, "cd", "champagne");
    CHECK(all.size() == 16);
    CHECK(findVariants(root, "cd", "noir").size() == 1);
    CHECK(findVariants(root, "cd", "argent").empty());
    CHECK(findVariants(root, "tuner", "champagne").empty());
    CHECK((findFinishes(root, "cd") == std::vector<std::string>{"champagne", "noir"}));

    // L'écran du Raspberry
    CHECK(pick(all, 1024, 600) == "paysage_16x9/petit");
    CHECK(pick(all, 1024, 768) == "paysage_4x3/petit");
    // Les définitions exactes
    CHECK(pick(all, 1920, 1080) == "paysage_16x9/fhd");
    CHECK(pick(all, 2560, 1440) == "paysage_16x9/2k5");
    CHECK(pick(all, 3840, 2160) == "paysage_16x9/4k");
    CHECK(pick(all, 1440, 1080) == "paysage_4x3/fhd");
    // Écran plus grand : la plus grande qui tient, de proportion la plus proche
    CHECK(pick(all, 1920, 1200) == "paysage_16x9/fhd");        // 16/10 : la plus grande qui tient
    CHECK(pick(all, 1600, 1200) == "paysage_4x3/fhd");         // 4/3 : 1440x1080 tient
    CHECK(pick(all, 1280, 720) == "paysage_16x9/petit");       // 1024x600 tient, fhd non
    CHECK(pick(all, 5000, 3000) == "paysage_16x9/4k");
    // Écran plus petit que tout : la plus petite, rognée par l'écran
    CHECK(pick(all, 800, 480) == "paysage_16x9/petit");
    // Orientation : d'après la forme, ou imposée
    CHECK(pick(all, 600, 1024) == "portrait_16x9/petit");
    CHECK(pick(all, 1080, 1920) == "portrait_16x9/fhd");
    CHECK(pick(all, 1024, 600, "portrait") == "portrait_16x9/petit");   // 600x1024 ne tient pas : la plus petite
    CHECK(pick(all, 1080, 1920, "paysage") == "paysage_4x3/petit");     // seules les petites tiennent dans 1080 de large
    // Options --resolution
    CHECK(pick(all, 1024, 600, "", "fhd") == "paysage_16x9/fhd");
    CHECK(pick(all, 1024, 600, "", "1920x1080") == "paysage_16x9/fhd");
    CHECK(pick(all, 1024, 600, "", "1920×1080") == "paysage_16x9/fhd");
    CHECK(pick(all, 1024, 600, "", "inconnue") == "paysage_16x9/petit");   // nom inconnu : choix normal
    CHECK(pick(all, 600, 1024, "", "fhd") == "portrait_16x9/fhd");        // 16/9 plus proche que 4/3
    CHECK(pick(all, 0, 0) == "paysage_16x9/petit");                       // écran inconnu : 1024x600

    // Une seule orientation exportée : on s'en sert, avec une explication
    const std::vector<Variant> landscapeOnly = findVariants(root, "cd", "noir");
    CHECK(pick(landscapeOnly, 600, 1024) == "paysage_16x9/petit");
    CHECK(pick({}, 1024, 600).empty() == false);                         // « aucune »
    std::string why;
    Request request;
    CHECK(chooseVariant({}, request, why) == nullptr);
    CHECK(!why.empty());

    int w = 0, h = 0;
    CHECK(parseResolution("1920x1080", w, h) && w == 1920 && h == 1080);
    CHECK(parseResolution("800X480", w, h) && w == 800 && h == 480);
    CHECK(!parseResolution("fhd", w, h));
    CHECK(!parseResolution("1920x", w, h));
    CHECK(!parseResolution("x1080", w, h));
    CHECK(!parseResolution("0x600", w, h));
    CHECK(!parseResolution("12ax600", w, h));

    fs::remove_all(root);
    return TEST_RESULT();
}
