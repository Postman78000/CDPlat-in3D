#include "library_index.h"

#include "metadata_resolver.h"
#include "text.h"

#include <algorithm>
#include <set>

namespace cdpusb {

namespace {

// Clé d'ordre « dossier physique » : dossier puis nom du fichier, ordre naturel
std::string pathKey(const std::string& relPath) {
    return foldKey(parentDir(relPath)) + '\x01' + foldKey(fileName(relPath));
}

} // namespace

void LibraryIndex::apply(const std::vector<IndexedTrack>& tracks) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const IndexedTrack& track : tracks) {
        tracks_[track.relPath] = track;
    }
    dirty_ = true;
}

void LibraryIndex::remove(const std::vector<std::string>& relPaths) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& path : relPaths) {
        tracks_.erase(path);
    }
    dirty_ = true;
}

void LibraryIndex::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    tracks_.clear();
    dirty_ = true;
}

size_t LibraryIndex::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return tracks_.size();
}

std::shared_ptr<const LibrarySnapshot> LibraryIndex::snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!dirty_ && cached_) {
        return cached_;
    }
    auto snap = std::make_shared<LibrarySnapshot>();
    for (const auto& [path, track] : tracks_) {
        (void)path;
        if (track.status == TrackStatus::Ok) {
            snap->tracks.push_back(track.meta);
        }
    }
    std::sort(snap->tracks.begin(), snap->tracks.end(), trackLess);

    // Albums : pistes consécutives de même identité
    std::map<std::string, uint32_t> albumOf;
    for (uint32_t i = 0; i < snap->tracks.size(); ++i) {
        const ResolvedTrack& track = snap->tracks[i];
        const std::string key = albumKeyOf(track);
        auto found = albumOf.find(key);
        if (found == albumOf.end()) {
            AlbumEntry album;
            album.key = key;
            album.artist = track.albumArtist.value;
            album.title = track.album.value;
            album.year = track.year.value;
            album.dir = track.albumDir;
            found = albumOf.emplace(key, static_cast<uint32_t>(snap->albums.size())).first;
            snap->albums.push_back(std::move(album));
        }
        snap->albums[found->second].tracks.push_back(i);
    }
    // Artistes (regroupés sans casse ni accents) et leurs albums, dans l'ordre
    std::map<std::string, uint32_t> artistOf;
    for (uint32_t a = 0; a < snap->albums.size(); ++a) {
        const std::string key = foldKey(snap->albums[a].artist);
        auto found = artistOf.find(key);
        if (found == artistOf.end()) {
            ArtistEntry artist;
            artist.name = snap->albums[a].artist;
            found = artistOf.emplace(key, static_cast<uint32_t>(snap->artists.size())).first;
            snap->artists.push_back(std::move(artist));
        }
        snap->artists[found->second].albums.push_back(a);
    }
    // Les pistes étant triées par artiste, les artistes sont déjà dans l'ordre

    // Ordre physique
    std::vector<std::pair<std::string, uint32_t>> keyed;
    keyed.reserve(snap->tracks.size());
    for (uint32_t i = 0; i < snap->tracks.size(); ++i) {
        keyed.emplace_back(pathKey(snap->tracks[i].relPath), i);
    }
    std::sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) {
        const int cmp = naturalCompare(a.first, b.first);
        return cmp != 0 ? cmp < 0 : a.second < b.second;
    });
    for (const auto& [key, index] : keyed) {
        snap->keys_.push_back(key);
        snap->byPath_.push_back(index);
    }
    cached_ = snap;
    dirty_ = false;
    return cached_;
}

FolderListing LibrarySnapshot::folder(const std::string& dir) const {
    FolderListing listing;
    std::set<std::string> seen;
    std::vector<std::string> folders;
    const std::string prefix = dir.empty() ? std::string() : dir + "/";
    for (const uint32_t index : byPath_) {
        const std::string& path = tracks[index].relPath;
        if (path.compare(0, prefix.size(), prefix) != 0) {
            continue;
        }
        const std::string rest = path.substr(prefix.size());
        const size_t slash = rest.find('/');
        if (slash == std::string::npos) {
            listing.tracks.push_back(index);
        } else {
            const std::string name = rest.substr(0, slash);
            if (seen.insert(name).second) {
                folders.push_back(name);
            }
        }
    }
    std::sort(folders.begin(), folders.end(), [](const std::string& a, const std::string& b) {
        return naturalCompare(foldKey(a), foldKey(b)) < 0;
    });
    listing.folders = std::move(folders);
    return listing;
}

std::vector<QueueItem> LibrarySnapshot::scope(ScopeKind kind, const std::string& value) const {
    std::vector<QueueItem> items;
    const auto add = [&](uint32_t index) {
        items.push_back({tracks[index].relPath, albumKeyOf(tracks[index])});
    };
    switch (kind) {
    case ScopeKind::Key:
        for (uint32_t i = 0; i < tracks.size(); ++i) {
            add(i);
        }
        break;
    case ScopeKind::Artist: {
        const std::string key = foldKey(value);
        for (const ArtistEntry& artist : artists) {
            if (foldKey(artist.name) == key) {
                for (const uint32_t album : artist.albums) {
                    for (const uint32_t track : albums[album].tracks) {
                        add(track);
                    }
                }
            }
        }
        break;
    }
    case ScopeKind::Album:
        for (const AlbumEntry& album : albums) {
            if (album.key == value) {
                for (const uint32_t track : album.tracks) {
                    add(track);
                }
            }
        }
        break;
    case ScopeKind::Folder: {
        // Le dossier et ses sous-dossiers, dans l'ordre physique
        const std::string prefix = value.empty() ? std::string() : value + "/";
        for (const uint32_t index : byPath_) {
            if (tracks[index].relPath.compare(0, prefix.size(), prefix) == 0) {
                add(index);
            }
        }
        break;
    }
    }
    return items;
}

size_t LibrarySnapshot::indexOf(const std::vector<QueueItem>& items, const std::string& relPath) {
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].path == relPath) {
            return i;
        }
    }
    return 0;
}

} // namespace cdpusb
