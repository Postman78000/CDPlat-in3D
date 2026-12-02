#pragma once

// Pochettes locales (EF-COV-01, étapes 1 et 2) : image intégrée aux étiquettes, puis image
// du dossier de l'album. Le contenu d'une clé n'est pas fiable (ENF-16) : tailles et
// dimensions sont bornées avant tout décodage, et toute erreur donne « pas de pochette ».
// PNG et JPEG seulement ; les images WebP du dossier sont ignorées (J6)

#include "usb_view.h"

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace cdpusb {

constexpr size_t kMaxCoverBytes = 8u * 1024 * 1024;   // taille du fichier ou de l'image intégrée
constexpr int kMaxCoverSide = 8192;                    // côté lu au plus
constexpr int kCoverSide = 512;                        // côté après réduction

// Décode un PNG ou un JPEG et le réduit à 512 pixels au plus, sans le déformer.
// nullptr : trop gros, illisible ou format inconnu
std::shared_ptr<const CoverImage> decodeCover(const uint8_t* data, size_t size);

// Image de face intégrée au fichier (type « Front Cover », sinon la première) ;
// vide s'il n'y en a pas
std::vector<uint8_t> embeddedPicture(const std::filesystem::path& file);

// Image du dossier : cover, folder, front, album, AlbumArt* (.jpg, .jpeg, .png), sans
// égard à la casse ; à défaut, la plus grande image à peu près carrée (rapport 0,8 à 1,25).
// Vide si rien ne convient
std::filesystem::path folderImage(const std::filesystem::path& directory);

// Pochette d'une piste : image intégrée, puis image du dossier de l'album (un dossier de
// disque « CD 1 » est remonté d'un niveau). nullptr : aucune
std::shared_ptr<const CoverImage> loadLocalCover(const std::filesystem::path& trackFile);

// Chargement hors du fil de l'interface : une clé réseau peut être lente. Seule la dernière
// demande compte. Le fil de travail est détaché à la destruction : une lecture bloquée sur
// un disque disparu ne doit jamais retarder l'arrêt
class CoverLoader {
public:
    CoverLoader();
    ~CoverLoader();
    CoverLoader(const CoverLoader&) = delete;
    CoverLoader& operator=(const CoverLoader&) = delete;

    // Remplace la demande en cours
    void request(std::filesystem::path trackFile);
    // Résultat de la dernière demande terminée, une seule fois. `found` faux : aucune image
    struct Result {
        bool found{false};
        std::shared_ptr<const CoverImage> image;
    };
    std::optional<Result> take();

private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        std::optional<std::filesystem::path> pending;
        uint64_t generation{0};
        std::optional<Result> done;
        bool stop{false};
    };
    static void work(std::shared_ptr<State> state);

    std::shared_ptr<State> state_;
};

} // namespace cdpusb
