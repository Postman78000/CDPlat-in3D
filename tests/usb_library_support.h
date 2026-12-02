#pragma once

// Aides des tests de la bibliothèque du lecteur USB : dossier temporaire, arbre de
// fichiers audio étiquetés avec TagLib (le programme n'a aucun encodeur : les
// fichiers de tests/data/usb sont copiés, puis leurs étiquettes réécrites)

#include "usb/library/metadata.h"
#include "usb/store/store.h"

#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace usbtest {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& name) {
        static std::atomic<int> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("cdp-usb-" + name + "-" + std::to_string(stamp) + "-" + std::to_string(++counter));
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    const fs::path& path() const { return path_; }
    fs::path operator/(const std::string& name) const { return path_ / fs::u8path(name); }

private:
    fs::path path_;
};

inline fs::path fixture(const std::string& name) {
    return fs::path(CDP_TEST_DATA) / name;
}

struct Tags {
    std::string title, artist, album, albumArtist, genre;
    int track{0};
    int disc{0};
    int year{0};
};

// Copie `source` (fichier de tests/data/usb) vers `root/relPath` et y écrit `tags`
inline bool makeTrack(const fs::path& root, const std::string& relPath, const std::string& source,
                      const Tags& tags = Tags()) {
    const fs::path target = root / fs::u8path(relPath);
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    fs::copy_file(fixture(source), target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        return false;
    }
    TagLib::FileRef ref(target.c_str());
    if (ref.isNull() || !ref.tag()) {
        return false;
    }
    TagLib::Tag* tag = ref.tag();
    const auto utf8 = [](const std::string& text) { return TagLib::String(text, TagLib::String::UTF8); };
    if (!tags.title.empty()) tag->setTitle(utf8(tags.title));
    if (!tags.artist.empty()) tag->setArtist(utf8(tags.artist));
    if (!tags.album.empty()) tag->setAlbum(utf8(tags.album));
    if (!tags.genre.empty()) tag->setGenre(utf8(tags.genre));
    if (tags.track > 0) tag->setTrack(static_cast<unsigned>(tags.track));
    if (tags.year > 0) tag->setYear(static_cast<unsigned>(tags.year));
    TagLib::PropertyMap props = ref.properties();
    if (!tags.albumArtist.empty()) props.replace("ALBUMARTIST", utf8(tags.albumArtist));
    if (tags.disc > 0) props.replace("DISCNUMBER", utf8(std::to_string(tags.disc)));
    ref.setProperties(props);
    return ref.save();
}

// Copie sans toucher aux étiquettes (fichiers volontairement abîmés)
inline bool copyTrack(const fs::path& root, const std::string& relPath, const std::string& source) {
    const fs::path target = root / fs::u8path(relPath);
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    fs::copy_file(fixture(source), target, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

inline void writeFile(const fs::path& path, const std::string& content) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

inline cdpusb::IndexedTrack sampleTrack(const std::string& relPath, int number) {
    using namespace cdpusb;
    IndexedTrack t;
    t.relPath = relPath;
    t.size = 1000 + number;
    t.mtime = 5000000000LL + number;
    t.raw.title = "Titre " + std::to_string(number);
    t.raw.artist = "Artiste";
    t.raw.album = "Album";
    t.raw.albumArtist = "Artiste";
    t.raw.genre = "Jazz";
    t.raw.track = number;
    t.raw.disc = 1;
    t.raw.year = 1999;
    t.raw.duration = 100.5 + number;
    t.meta.relPath = relPath;
    t.meta.albumDir = "Artiste/Album";
    t.meta.duration = t.raw.duration;
    const auto text = [](const std::string& v, Source s, int c) {
        TextField f;
        f.value = v;
        f.source = s;
        f.confidence = c;
        return f;
    };
    const auto numberField = [](int v, Source s, int c) {
        NumberField f;
        f.value = v;
        f.source = s;
        f.confidence = c;
        return f;
    };
    t.meta.albumArtist = text("Artiste", Source::Tag, 100);
    t.meta.artist = text("Artiste", Source::Folder, 70);
    t.meta.album = text("Album \"é\"", Source::Folder, 70);
    t.meta.title = text(t.raw.title, Source::Tag, 100);
    t.meta.genre = text("Jazz", Source::Tag, 100);
    t.meta.track = numberField(number, Source::File, 50);
    t.meta.disc = numberField(1, Source::Folder, 70);
    t.meta.year = numberField(1999, Source::Coherence, 80);
    return t;
}

} // namespace usbtest
