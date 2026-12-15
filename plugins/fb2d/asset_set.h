#pragma once

// Images d'une définition d'écran exportées par tools/export_2d (issue #33) : un dossier avec
// description.json et des PNG. Les images sont lues à la demande et gardées en mémoire.

#include "image.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace fb2d {

class AssetSet {
public:
    // false : `error` précise la cause (dossier, description.json ou fond.png illisible)
    bool load(const std::filesystem::path& folder, std::string& error);

    const std::filesystem::path& folder() const { return folder_; }
    const nlohmann::json& description() const { return description_; }
    // Taille de l'image complète, en pixels
    int width() const { return width_; }
    int height() const { return height_; }
    // Pixels par unité de la scène
    float scale() const { return scale_; }
    // Taille de la scène (mise en page ajustée à l'écran) et orientation de l'image
    float sceneWidth() const { return description_.value("scene", nlohmann::json::object()).value("largeur", 0.0f); }
    float sceneHeight() const { return description_.value("scene", nlohmann::json::object()).value("hauteur", 0.0f); }
    // Format compact (1920 x 300 unités) d'un appareil de la pile
    bool compact() const { return description_.value("format", std::string()) == "compact"; }
    bool portrait() const { return description_.value("orientation", std::string()) == "portrait"; }

    // Image d'un fichier du dossier ; nulle si elle manque ou ne se décode pas
    std::shared_ptr<const Image> image(const std::string& file) const;
    // Mémoire occupée par les images lues
    size_t bytes() const;

private:
    std::filesystem::path folder_;
    nlohmann::json description_;
    int width_{0};
    int height_{0};
    float scale_{1};
    mutable std::map<std::string, std::shared_ptr<const Image>> cache_;
};

// IRect d'un objet JSON {x, y, w, h}
IRect rectFrom(const nlohmann::json& value);

} // namespace fb2d
