#pragma once

// Pochettes des albums du carrousel (issue #25), chargées hors du fil de rendu : image locale de
// l'album d'abord si le réglage le permet (EF-COV-01), puis la déclinaison du cache commun la
// plus proche de la taille affichée (EF-COV-14). Aucune requête réseau ici : le réseau passe par
// le CoverService. Le fil de travail est détaché à la destruction, comme celui de CoverLoader

#include "usb_view.h"

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace cdpusb {

class AlbumArtLoader {
public:
    struct Request {
        std::string albumKey;
        std::string coverKey;                  // coverKey(artiste, album)
        std::filesystem::path firstTrack;      // vide : pas d'image locale cherchée
    };
    struct Result {
        std::string albumKey;
        std::shared_ptr<const CoverImage> image;   // nullptr : aucune pochette pour l'instant
    };

    // `side` : taille affichée de la plus grande pochette du carrousel, en pixels
    AlbumArtLoader(std::filesystem::path cacheDir, int side);
    ~AlbumArtLoader();
    AlbumArtLoader(const AlbumArtLoader&) = delete;
    AlbumArtLoader& operator=(const AlbumArtLoader&) = delete;

    // Ajoute une demande (une seule par album en attente)
    void request(Request request);
    // Abandonne les demandes en attente des albums qui ne sont plus visibles
    void keepOnly(const std::unordered_set<std::string>& albumKeys);
    std::vector<Result> take();

private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<Request> pending;
        std::vector<Result> done;
        bool stop{false};
        std::filesystem::path cacheDir;
        int side{256};
    };
    static void work(std::shared_ptr<State> state);
    static std::shared_ptr<const CoverImage> load(const State& state, const Request& request);

    std::shared_ptr<State> state_;
};

} // namespace cdpusb
