#include "definition_choice.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>

namespace fb2d {

namespace fs = std::filesystem;

namespace {

// Deux surfaces qui diffèrent de moins que ceci sont tenues pour égales : la proportion les départage
constexpr double kAreaTolerance = 0.02;

double aspectOf(const Variant& v) { return static_cast<double>(v.width) / v.height; }

double aspectGap(const Variant& v, double screenAspect) { return std::fabs(std::log(aspectOf(v) / screenAspect)); }

long area(const Variant& v) { return static_cast<long>(v.width) * v.height; }

// La plus grande image de la liste ; à surface égale, la proportion la plus proche de celle de l'écran
const Variant* largest(const std::vector<const Variant*>& list, double screenAspect) {
    const Variant* chosen = nullptr;
    for (const Variant* v : list) {
        if (!chosen) {
            chosen = v;
            continue;
        }
        const double ratio = static_cast<double>(area(*v)) / static_cast<double>(area(*chosen));
        if (ratio > 1.0 + kAreaTolerance ||
            (ratio >= 1.0 - kAreaTolerance && aspectGap(*v, screenAspect) < aspectGap(*chosen, screenAspect))) {
            chosen = v;
        }
    }
    return chosen;
}

// La proportion la plus proche de celle de l'écran
const Variant* closestAspect(const std::vector<const Variant*>& list, double screenAspect) {
    const Variant* chosen = list.front();
    for (const Variant* v : list) {
        if (aspectGap(*v, screenAspect) < aspectGap(*chosen, screenAspect)) {
            chosen = v;
        }
    }
    return chosen;
}

std::vector<std::string> subfolders(const fs::path& folder) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder, ec)) {
        if (entry.is_directory(ec)) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

} // namespace

bool parseResolution(const std::string& text, int& width, int& height) {
    // « x », « X » ou le signe multiplié (UTF-8 : C3 97) séparent les deux nombres
    std::string t;
    for (size_t i = 0; i < text.size(); ++i) {
        if (static_cast<unsigned char>(text[i]) == 0xC3 && i + 1 < text.size() &&
            static_cast<unsigned char>(text[i + 1]) == 0x97) {
            t += 'x';
            ++i;
        } else {
            t += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
        }
    }
    const size_t cut = t.find('x');
    if (cut == std::string::npos || cut == 0 || cut + 1 >= t.size()) {
        return false;
    }
    char* end = nullptr;
    const long w = std::strtol(t.c_str(), &end, 10);
    if (end != t.c_str() + cut) {
        return false;
    }
    const long h = std::strtol(t.c_str() + cut + 1, &end, 10);
    if (*end != '\0' || w <= 0 || h <= 0 || w > 20000 || h > 20000) {
        return false;
    }
    width = static_cast<int>(w);
    height = static_cast<int>(h);
    return true;
}

std::vector<std::string> findFinishes(const fs::path& root, const std::string& device) {
    return subfolders(root / device);
}

std::vector<Variant> findVariants(const fs::path& root, const std::string& device, const std::string& finish) {
    std::vector<Variant> variants;
    const fs::path base = root / device / finish;
    for (const std::string& shape : subfolders(base)) {
        const size_t cut = shape.find('_');
        if (cut == std::string::npos) {
            continue;
        }
        const std::string orientation = shape.substr(0, cut);
        if (orientation != "paysage" && orientation != "portrait") {
            continue;
        }
        for (const std::string& definition : subfolders(base / shape)) {
            const fs::path folder = base / shape / definition;
            std::ifstream in(folder / "description.json", std::ios::binary);
            if (!in) {
                continue;
            }
            const nlohmann::json description = nlohmann::json::parse(in, nullptr, false);
            if (!description.is_object() || !description.contains("definition")) {
                continue;
            }
            Variant v;
            v.folder = folder;
            v.device = device;
            v.finish = finish;
            v.ratio = shape.substr(cut + 1);
            v.definition = definition;
            v.portrait = orientation == "portrait";
            v.compact = v.ratio == "pile";
            v.width = description["definition"].value("largeur", 0);
            v.height = description["definition"].value("hauteur", 0);
            if (v.width > 0 && v.height > 0) {
                variants.push_back(std::move(v));
            }
        }
    }
    return variants;
}

bool wantsPile(const Request& request) {
    int w = request.screenWidth, h = request.screenHeight;
    int rw = 0, rh = 0;
    if (parseResolution(request.resolution, rw, rh)) {
        w = rw;
        h = rh;
    }
    if (w <= 0 || h <= 0 || request.orientation == "portrait") {
        return false;
    }
    const double aspect = static_cast<double>(w) / h;
    // 5/3 (1,67) : un appareil à la fois, comme le 4/3 ; 16/10 (1,60) et 16/9 (1,78) : la pile
    const bool fiveThirds = std::fabs(aspect - 5.0 / 3.0) < 0.02;
    return w >= 1280 && aspect >= 1.55 && !fiveThirds;
}

const Variant* choosePile(const std::vector<Variant>& variants, const Request& request, std::string& why) {
    why.clear();
    int screenW = request.screenWidth, screenH = request.screenHeight;
    int rw = 0, rh = 0;
    if (parseResolution(request.resolution, rw, rh)) {
        screenW = rw;
        screenH = rh;
    }
    const Variant* chosen = nullptr;
    const Variant* smallest = nullptr;
    for (const Variant& v : variants) {
        if (!v.compact) {
            continue;
        }
        // Scène de la pile : 1920 x 1080 unités, soit 9/16 de la largeur
        const int stackHeight = static_cast<int>(std::lround(v.width * 1080.0 / 1920.0));
        if (!smallest || v.width < smallest->width) {
            smallest = &v;
        }
        if (!request.resolution.empty() && v.definition == request.resolution) {
            why = "définition demandée : " + v.definition + " (pile " + std::to_string(v.width) + "x" + std::to_string(stackHeight) + ")";
            return &v;
        }
        if (v.width <= screenW && stackHeight <= screenH && (!chosen || v.width > chosen->width)) {
            chosen = &v;
        }
    }
    if (!chosen) {
        chosen = smallest;
        why = "aucune pile ne tient dans l'écran, la plus petite est prise";
    }
    if (chosen) {
        why += (why.empty() ? "" : "; ") + std::string("pile ") + chosen->definition + " (" + std::to_string(chosen->width) + "x" +
               std::to_string(static_cast<int>(std::lround(chosen->width * 1080.0 / 1920.0))) + ")";
    }
    return chosen;
}

const Variant* chooseVariant(const std::vector<Variant>& variants, const Request& request, std::string& why) {
    why.clear();
    if (variants.empty()) {
        why = "aucune définition exportée";
        return nullptr;
    }
    int screenW = request.screenWidth;
    int screenH = request.screenHeight;

    // Résolution demandée : une définition exacte, ou à défaut l'écran à viser
    std::string wantedName;
    if (!request.resolution.empty()) {
        int w = 0, h = 0;
        if (parseResolution(request.resolution, w, h)) {
            screenW = w;
            screenH = h;
        } else {
            wantedName = request.resolution;
        }
    }
    if (screenW <= 0 || screenH <= 0) {
        screenW = 1024;
        screenH = 600;
    }

    std::string orientation = request.orientation;
    if (orientation != "paysage" && orientation != "portrait") {
        orientation = screenW >= screenH ? "paysage" : "portrait";
    }
    const bool portrait = orientation == "portrait";

    std::vector<const Variant*> pool;
    for (const Variant& v : variants) {
        if (v.compact) {
            continue;
        }
        if (v.portrait == portrait) {
            pool.push_back(&v);
        }
    }
    if (pool.empty()) {
        why = "aucune définition " + orientation + " exportée, " + (portrait ? "paysage" : "portrait") + " utilisé";
        for (const Variant& v : variants) {
            if (!v.compact) {
                pool.push_back(&v);
            }
        }
    }
    if (pool.empty()) {
        why = "aucune définition exportée";
        return nullptr;
    }

    const double screenAspect = static_cast<double>(screenW) / screenH;
    const auto describe = [&](const Variant& v, const std::string& reason) {
        why += (why.empty() ? "" : "; ") + reason + " : " + v.definition + " " + v.ratio + " (" +
               std::to_string(v.width) + "x" + std::to_string(v.height) + ", " +
               (v.portrait ? "portrait" : "paysage") + ")";
    };

    if (!wantedName.empty()) {
        std::vector<const Variant*> named;
        for (const Variant* v : pool) {
            if (v->definition == wantedName) {
                named.push_back(v);
            }
        }
        if (!named.empty()) {
            const Variant* chosen = closestAspect(named, screenAspect);
            describe(*chosen, "définition demandée");
            return chosen;
        }
        why += (why.empty() ? "" : "; ") + std::string("définition « ") + wantedName + " » absente";
    }

    // Définition exactement de la taille voulue : c'est elle
    std::vector<const Variant*> exact;
    std::vector<const Variant*> fits;
    for (const Variant* v : pool) {
        if (v->width == screenW && v->height == screenH) {
            exact.push_back(v);
        }
        if (v->width <= screenW && v->height <= screenH) {
            fits.push_back(v);
        }
    }
    if (!exact.empty()) {
        describe(*exact.front(), "taille exacte de l'écran");
        return exact.front();
    }
    if (!fits.empty()) {
        const Variant* chosen = largest(fits, screenAspect);
        describe(*chosen, "plus grande définition qui tient dans " + std::to_string(screenW) + "x" +
                              std::to_string(screenH));
        return chosen;
    }
    // Rien ne tient : la plus petite, qui sera rognée par les bords de l'écran
    const Variant* smallest = pool.front();
    for (const Variant* v : pool) {
        if (area(*v) < area(*smallest) ||
            (area(*v) == area(*smallest) && aspectGap(*v, screenAspect) < aspectGap(*smallest, screenAspect))) {
            smallest = v;
        }
    }
    describe(*smallest, "aucune définition ne tient dans " + std::to_string(screenW) + "x" +
                            std::to_string(screenH) + ", la plus petite est prise");
    return smallest;
}

} // namespace fb2d
