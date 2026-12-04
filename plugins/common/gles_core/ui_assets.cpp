#include "ui_assets.h"

#include "plugins/common/ui_pack/ui_pack.h"

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>

// Copie privée du décodeur : le plugin et les tests définissent déjà la leur
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace cdp3d {

namespace {

bool readJsonImpl(const std::string& path, nlohmann::json& out, std::string& error) {
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    if (!resources) {
        error = "pack d'interface indisponible";
        return false;
    }
    return resources->json(path, out, error);
}

const char* qualityKey(Quality quality) {
    return quality == Quality::Low ? "basse" : quality == Quality::Medium ? "moyenne" : "haute";
}

struct IconSet {
    const cdpack::UiResources* owner{nullptr};
    std::vector<std::string> names;
    std::vector<std::string> images;
    std::string error;
};

std::mutex setMutex;

// Jeu d'icônes relu quand le service partagé change
const IconSet& iconSet(const std::string& name) {
    static std::map<std::string, IconSet> sets;
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    IconSet& set = sets[name];
    if (set.owner == resources.get() && resources) {
        return set;
    }
    set = IconSet();
    set.owner = resources.get();
    nlohmann::json doc;
    if (!readPackJson("commun/icones.json", doc, set.error)) {
        return set;
    }
    if (!doc.contains(name) || !doc[name].is_array()) {
        set.error = "commun/icones.json : jeu « " + name + " » absent";
        return set;
    }
    for (const auto& item : doc[name]) {
        if (!item.is_object() || !item.contains("nom") || !item["nom"].is_string() ||
            !item.contains("image") || !item["image"].is_string()) {
            set.error = "commun/icones.json : « " + name + " » : chaque icône a un nom et une image";
            set.names.clear();
            set.images.clear();
            return set;
        }
        set.names.push_back(item["nom"].get<std::string>());
        set.images.push_back(item["image"].get<std::string>());
    }
    return set;
}

} // namespace

bool readPackJson(const std::string& logicalPath, nlohmann::json& out, std::string& error) {
    return readJsonImpl(logicalPath, out, error);
}

bool loadPackImage(const std::string& logicalPath, ImageData& out, std::string& error) {
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    if (!resources) {
        error = "pack d'interface indisponible";
        return false;
    }
    cdpack::Bytes bytes;
    if (!resources->bytes(logicalPath, bytes, error)) {
        return false;
    }
    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width,
                                            &height, &channels, 4);
    if (!pixels) {
        error = logicalPath + " : image PNG illisible";
        return false;
    }
    out.resize(width, height);
    std::copy(pixels, pixels + out.rgba.size(), out.rgba.begin());
    stbi_image_free(pixels);
    return true;
}

bool loadPackTexture(const std::string& name, Quality quality, PackTexture& out, std::string& error) {
    nlohmann::json doc;
    if (!readPackJson("commun/textures.json", doc, error)) {
        return false;
    }
    const std::string where = "commun/textures.json : /" + name;
    if (!doc.contains(name) || !doc[name].is_object()) {
        error = where + " absente";
        return false;
    }
    const nlohmann::json& entry = doc[name];
    std::string path;
    if (entry.contains("images") && entry["images"].is_object()) {
        const auto it = entry["images"].find(qualityKey(quality));
        if (it == entry["images"].end() || !it->is_string()) {
            error = where + "/images/" + qualityKey(quality) + " absente";
            return false;
        }
        path = it->get<std::string>();
    } else if (entry.contains("image") && entry["image"].is_string()) {
        path = entry["image"].get<std::string>();
    } else {
        error = where + " : « image » ou « images » attendu";
        return false;
    }
    const std::string repeat = entry.value("repetition", std::string());
    if (repeat != "repeter" && repeat != "bord") {
        error = where + "/repetition = " + repeat + " ; attendu : repeter ou bord";
        return false;
    }
    if (!entry.contains("mipmaps") || !entry["mipmaps"].is_boolean()) {
        error = where + "/mipmaps : vrai ou faux attendu";
        return false;
    }
    PackTexture texture;
    if (!loadPackImage(path, texture.image, error)) {
        return false;
    }
    texture.wrap = repeat == "repeter" ? Wrap::Repeat : Wrap::Clamp;
    texture.mipmaps = entry["mipmaps"].get<bool>();
    out = std::move(texture);
    return true;
}

float packTextureScale(const std::string& name) {
    nlohmann::json doc;
    std::string error;
    if (!readPackJson("commun/textures.json", doc, error) || !doc.contains(name) || !doc[name].is_object()) {
        return 0;
    }
    const auto it = doc[name].find("echelle");
    return it != doc[name].end() && it->is_number() ? it->get<float>() : 0.0f;
}

ImageData loadIconAtlas(const std::string& set, int columns, int rows, std::string& error) {
    std::lock_guard<std::mutex> lock(setMutex);
    const IconSet& icons = iconSet(set);
    if (!icons.error.empty()) {
        error = icons.error;
        return {};
    }
    if (icons.images.empty() || static_cast<int>(icons.images.size()) > columns * rows) {
        error = "commun/icones.json : « " + set + " » : 1 à " + std::to_string(columns * rows) +
                " icônes attendues";
        return {};
    }
    ImageData atlas;
    int cell = 0;
    for (size_t i = 0; i < icons.images.size(); ++i) {
        ImageData image;
        if (!loadPackImage(icons.images[i], image, error)) {
            return {};
        }
        if (image.width != image.height || (cell != 0 && image.width != cell)) {
            error = icons.images[i] + " : image carrée, de la taille des autres icônes, attendue";
            return {};
        }
        if (cell == 0) {
            cell = image.width;
            atlas.resize(columns * cell, rows * cell);
        }
        const int left = static_cast<int>(i % columns) * cell;
        const int top = static_cast<int>(i / columns) * cell;
        for (int y = 0; y < cell; ++y) {
            std::copy(image.at(0, y), image.at(0, y) + cell * 4, atlas.at(left, top + y));
        }
    }
    return atlas;
}

int packIconIndex(const std::string& set, const std::string& name) {
    std::lock_guard<std::mutex> lock(setMutex);
    const IconSet& icons = iconSet(set);
    for (size_t i = 0; i < icons.names.size(); ++i) {
        if (icons.names[i] == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool loadPackFont(const std::string& role, std::vector<unsigned char>& data, std::string& error) {
    nlohmann::json doc;
    if (!readPackJson("commun/polices.json", doc, error)) {
        return false;
    }
    const auto it = doc.find(role);
    if (it == doc.end() || !it->is_object() || !it->contains("fichier") || !(*it)["fichier"].is_string()) {
        error = "commun/polices.json : /" + role + "/fichier absent";
        return false;
    }
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    cdpack::Bytes bytes;
    if (!resources || !resources->bytes((*it)["fichier"].get<std::string>(), bytes, error)) {
        return false;
    }
    data.assign(bytes.begin(), bytes.end());
    return true;
}

namespace {

struct MatrixFont {
    const cdpack::UiResources* owner{nullptr};
    uint8_t glyphs[95][7]{};
};

} // namespace

const uint8_t* matrixGlyph(unsigned char code) {
    static std::mutex mutex;
    static MatrixFont font;
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    std::lock_guard<std::mutex> lock(mutex);
    if (font.owner != resources.get()) {
        font = MatrixFont();
        font.owner = resources.get();
        nlohmann::json doc;
        std::string error;
        if (resources && resources->json("polices/matrice_5x7.json", doc, error) &&
            doc.contains("glyphes") && doc["glyphes"].is_array()) {
            const auto& list = doc["glyphes"];
            for (size_t g = 0; g < std::min<size_t>(list.size(), 95); ++g) {
                for (size_t row = 0; row < std::min<size_t>(list[g].size(), 7); ++row) {
                    const std::string bits = list[g][row].get<std::string>();
                    uint8_t value = 0;
                    for (size_t col = 0; col < 5 && col < bits.size(); ++col) {
                        value = static_cast<uint8_t>((value << 1) | (bits[col] == '#' ? 1 : 0));
                    }
                    font.glyphs[g][row] = value;
                }
            }
        }
    }
    return font.glyphs[code >= 0x20 && code <= 0x7e ? code - 0x20 : 0];
}

} // namespace cdp3d
