#include "asset_set.h"

#include <fstream>
#include <sstream>

// Copie privée du décodeur PNG : les autres modules définissent déjà la leur
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace fb2d {

IRect rectFrom(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {};
    }
    return {value.value("x", 0), value.value("y", 0), value.value("w", 0), value.value("h", 0)};
}

bool AssetSet::load(const std::filesystem::path& folder, std::string& error) {
    folder_ = folder;
    cache_.clear();
    std::ifstream in(folder / "description.json", std::ios::binary);
    if (!in) {
        error = "description.json introuvable dans " + folder.string();
        return false;
    }
    std::ostringstream content;
    content << in.rdbuf();
    description_ = nlohmann::json::parse(content.str(), nullptr, false);
    if (!description_.is_object() || !description_.contains("definition") ||
        !description_.contains("elements")) {
        error = "description.json invalide dans " + folder.string();
        return false;
    }
    width_ = description_["definition"].value("largeur", 0);
    height_ = description_["definition"].value("hauteur", 0);
    scale_ = description_.value("echelle", 1.0f);
    const std::string background = description_.value("fond", "fond.png");
    const std::shared_ptr<const Image> fond = image(background);
    if (!fond || fond->width != width_ || fond->height != height_) {
        error = background + " manquant ou de taille inattendue dans " + folder.string();
        return false;
    }
    return true;
}

std::shared_ptr<const Image> AssetSet::image(const std::string& file) const {
    const auto found = cache_.find(file);
    if (found != cache_.end()) {
        return found->second;
    }
    std::shared_ptr<const Image> result;
    int width = 0, height = 0, channels = 0;
    // Lecture du fichier puis décodage en mémoire (le décodeur du socle n'ouvre pas de fichier)
    std::ifstream in(folder_ / file, std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    const std::string content = bytes.str();
    stbi_uc* pixels = content.empty()
                          ? nullptr
                          : stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(content.data()),
                                                  static_cast<int>(content.size()), &width, &height,
                                                  &channels, 4);
    if (pixels) {
        auto decoded = std::make_shared<Image>();
        decoded->width = width;
        decoded->height = height;
        decoded->rgba.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
        stbi_image_free(pixels);
        result = std::move(decoded);
    }
    cache_[file] = result;
    return result;
}

size_t AssetSet::bytes() const {
    size_t total = 0;
    for (const auto& [name, image] : cache_) {
        if (image) {
            total += image->rgba.size();
        }
    }
    return total;
}

} // namespace fb2d
