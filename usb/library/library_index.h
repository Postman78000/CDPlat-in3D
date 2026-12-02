#pragma once

// Index en mémoire d'une clé : artistes, albums, pistes et dossiers (§8.1). Il se
// remplit au fil du scan et se lit par des instantanés immuables, que le fil de
// rendu peut parcourir sans verrou

#include "metadata.h"
#include "usb/playback/play_queue.h"
#include "usb/store/store.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdpusb {

struct AlbumEntry {
    std::string key;              // albumKeyOf
    std::string artist;           // artiste de l'album
    std::string title;
    int year{0};
    std::string dir;              // dossier de l'album
    std::vector<uint32_t> tracks; // indices dans LibrarySnapshot::tracks, dans l'ordre
};

struct ArtistEntry {
    std::string name;
    std::vector<uint32_t> albums; // indices dans LibrarySnapshot::albums
};

struct FolderListing {
    std::vector<std::string> folders;   // noms, ordre naturel
    std::vector<uint32_t> tracks;       // indices dans LibrarySnapshot::tracks
};

class LibrarySnapshot {
public:
    // Pistes lisibles, dans l'ordre d'affichage (EF-ID-08)
    std::vector<ResolvedTrack> tracks;
    std::vector<AlbumEntry> albums;     // ordre : artiste de l'album, année, titre
    std::vector<ArtistEntry> artists;   // ordre de tri sans casse ni accents

    // Vue « Dossiers » : sous-dossiers et pistes directes de `dir` (vide : racine)
    FolderListing folder(const std::string& dir) const;

    // Pistes de la portée dans l'ordre de lecture naturel (EF-PLY-14). `value` :
    // nom d'artiste, clé d'album ou dossier relatif ; vide pour la clé entière
    std::vector<QueueItem> scope(ScopeKind kind, const std::string& value) const;
    // Indice dans scope() de la piste `relPath` ; 0 si elle n'y est pas
    static size_t indexOf(const std::vector<QueueItem>& items, const std::string& relPath);

    size_t trackCount() const { return tracks.size(); }

private:
    friend class LibraryIndex;
    std::vector<uint32_t> byPath_;      // indices triés par dossier puis nom naturel
    std::vector<std::string> keys_;     // clé de tri de byPath_
};

class LibraryIndex {
public:
    // Remplace ou ajoute ces pistes (par chemin relatif). Les pistes illisibles
    // sont gardées mais sorties des instantanés
    void apply(const std::vector<IndexedTrack>& tracks);
    void remove(const std::vector<std::string>& relPaths);
    void clear();
    size_t size() const;
    // Instantané à jour. Reconstruit au besoin : le coût est proportionnel au
    // nombre de pistes, à ne pas demander plus de quelques fois par seconde
    std::shared_ptr<const LibrarySnapshot> snapshot();

private:
    mutable std::mutex mutex_;
    std::map<std::string, IndexedTrack> tracks_;
    std::shared_ptr<const LibrarySnapshot> cached_;
    bool dirty_{true};
};

} // namespace cdpusb
