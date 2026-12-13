#pragma once

// Recherche d'une pochette par nom sur MusicBrainz (§7.2, EF-COV-02, 03, 05, 09). Sans réseau
// propre : tout passe par IHttpClient et la file commune des requêtes (RequestGate).
// Ce mécanisme n'utilise jamais l'identifiant de disque du lecteur de CD.

#include "http.h"

#include <nlohmann/json_fwd.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <vector>

namespace cdpusb {

struct AlbumQuery {
    std::string artist;
    std::string album;
    int year{0};
    int trackCount{0};
    std::vector<std::string> titles;      // titres des pistes de l'album local
};

enum class SearchStatus {
    Found,        // une cible a été retenue
    NotFound,     // la recherche a abouti sans résultat : à mettre en cache négatif
    Transient     // réseau coupé, 503, réponse illisible : pas de cache négatif (EF-COV-06)
};

// Image à demander à Cover Art Archive
struct CoverTarget {
    bool releaseGroup{true};
    std::string mbid;
    std::string cacheName() const { return (releaseGroup ? "cover_rg-" : "cover_") + mbid; }
};

struct SearchResult {
    SearchStatus status{SearchStatus::NotFound};
    CoverTarget target;
    std::string title;    // titre de la sortie retenue sur MusicBrainz ; vide si inconnu
    int year{0};          // année de la sortie retenue ; 0 si inconnue
    int requests{0};      // requêtes de recherche faites (téléchargements d'images exclus)
};

// Au plus 7 requêtes de recherche par album (EF-COV-09, P7)
constexpr int kMaxSearchRequests = 7;

struct MusicBrainzSettings {
    std::string server{"https://musicbrainz.org"};
    std::string userAgent;
    // Délais après un 503 : 2, 4, 8 s, puis abandon (EF-COV-05)
    std::vector<std::chrono::milliseconds> backoff{std::chrono::seconds(2), std::chrono::seconds(4),
                                                   std::chrono::seconds(8)};
    const std::atomic<bool>* cancel{nullptr};
};

// Cherche la pochette d'un album. `query.artist` ne doit pas être « Artiste inconnu »
SearchResult findCover(IHttpClient& http, const MusicBrainzSettings& settings, const AlbumQuery& query);

// ------------------------------------------------------------------ éléments testables
// Caractères spéciaux de Lucene précédés d'une barre oblique inverse (EF-COV-02)
std::string luceneEscape(const std::string& text);
// Encodage de pourcentage d'un composant d'URL
std::string urlEncode(const std::string& text);
// Retire « (Remastered) », « (Deluxe Edition) », « [Disc 1] » et formes voisines
std::string stripEditionSuffix(const std::string& album);
// 1 − distance de Levenshtein / longueur de la plus longue chaîne, sans casse ni accents
double similarity(const std::string& a, const std::string& b);
// « Artistes divers » sous ses formes courantes
bool isVariousArtists(const std::string& artist);
// « Artiste inconnu » sous ses formes courantes : aucune recherche en ligne
bool isUnknownArtist(const std::string& artist);
// En-tête User-Agent : « CDPlat-in3D/<version> ( <contact> ) » (EF-COV-05, EF-COV-10)
std::string makeUserAgent(const std::string& version, const std::string& contact);
// Adresse de contact acceptable : nom@domaine, sans espace ni caractère de contrôle (EF-COV-10)
bool validContact(const std::string& contact);

} // namespace cdpusb
