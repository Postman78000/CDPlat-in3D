#include "metadata_resolver.h"

#include "text.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <regex>
#include <set>

namespace cdpusb {

namespace {

// std::regex récursif : les noms sont bornés pour ne jamais épuiser la pile
constexpr size_t kMaxNameBytes = 512;

std::vector<std::string> split(const std::string& path) {
    std::vector<std::string> parts;
    size_t begin = 0;
    while (begin <= path.size()) {
        const size_t end = path.find('/', begin);
        const size_t stop = end == std::string::npos ? path.size() : end;
        if (stop > begin) {
            parts.push_back(path.substr(begin, stop - begin));
        }
        if (end == std::string::npos) {
            break;
        }
        begin = end + 1;
    }
    return parts;
}

std::string join(const std::vector<std::string>& parts, size_t count) {
    std::string out;
    for (size_t i = 0; i < count && i < parts.size(); ++i) {
        if (i > 0) {
            out += '/';
        }
        out += parts[i];
    }
    return out;
}

std::string stem(const std::string& name) {
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0 || name.size() - dot > 6) {
        return name;
    }
    for (size_t i = dot + 1; i < name.size(); ++i) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
            return name;
        }
    }
    return name.substr(0, dot);
}

const std::regex& re(const char* key) {
    static const std::map<std::string, std::regex> table = [] {
        std::map<std::string, std::regex> t;
        const auto add = [&t](const char* name, const char* pattern, bool icase) {
            t.emplace(name, std::regex(pattern, icase ? std::regex::ECMAScript | std::regex::icase
                                                      : std::regex::ECMAScript));
        };
        add("bracket",
            R"(\[\s*(?:flac|mp3|wav|aiff?|alac|aac|ogg|opus|ape|wv|web|cd|vinyl|lossless|cbr|vbr|v[0-2]|\d{2,3}(?:\s*k(?:bps)?)?|\d{2}\s*bit|\d{2}[-/]\d{2,3}(?:\s*khz)?)\s*\])",
            true);
        add("year", R"(\(\s*((?:19|20)\d{2})\s*\))", false);
        add("disc", R"(^(?:cd|disc|disk|disque)\s*[-_ ]?\s*(\d{1,2})$)", true);
        add("folderYearFirst", R"(^\[((?:19|20)\d{2})\]\s*(.+)$)", false);
        add("folderArtistYearAlbum", R"(^(.+?)\s+-\s+((?:19|20)\d{2})\s+-\s+(.+)$)", false);
        add("folderArtistAlbum", R"(^(.+?)\s+-\s+(.+)$)", false);
        add("fileTrackArtistTitle", R"(^(\d{1,2})\s+-\s+(.+?)\s+-\s+(.+)$)", false);
        add("fileDiscTrack", R"(^([1-9])-(\d{2})(?:\s*[-.]\s*|\s+)(.+)$)", false);
        add("fileDnn", R"(^([1-9])(\d{2})\s*-\s*(.+)$)", false);
        add("fileTrackTitle", R"(^(\d{1,2})(?:\s*[-.]\s*|\s+)(.+)$)", false);
        add("fileArtistTitle", R"(^(.+?)\s+-\s+(.+)$)", false);
        return t;
    }();
    return table.at(key);
}

int toInt(const std::string& text) {
    return std::atoi(text.c_str());
}

bool allDigits(const std::string& text) {
    return !text.empty() && std::all_of(text.begin(), text.end(),
                                        [](char c) { return c >= '0' && c <= '9'; });
}

struct FolderInfo {
    std::string artist;   // nom d'artiste lu dans le motif du dossier
    std::string album;
    int year{0};
};

FolderInfo parseFolderName(const std::string& rawName) {
    FolderInfo info;
    int parenYear = 0;
    const std::string name = normalizeName(rawName, &parenYear);
    std::smatch m;
    if (std::regex_match(name, m, re("folderYearFirst"))) {
        info.year = toInt(m[1]);
        info.album = trim(m[2].str());
    } else if (std::regex_match(name, m, re("folderArtistYearAlbum"))) {
        info.artist = trim(m[1].str());
        info.year = toInt(m[2]);
        info.album = trim(m[3].str());
    } else if (std::regex_match(name, m, re("folderArtistAlbum"))) {
        const std::string left = trim(m[1].str());
        const std::string right = trim(m[2].str());
        const bool leftYear = left.size() == 4 && allDigits(left) &&
                              (left.compare(0, 2, "19") == 0 || left.compare(0, 2, "20") == 0);
        if (leftYear) {
            info.year = toInt(left);        // « 2001 - Album »
            info.album = right;
        } else {
            info.artist = left;
            info.album = right;
        }
    } else {
        info.album = name;
    }
    if (parenYear != 0) {
        info.year = parenYear;
    }
    if (info.album.empty()) {
        info.album = name;
    }
    return info;
}

struct FileInfo {
    int track{0};
    int disc{0};
    int year{0};
    std::string artist;
    std::string title;
};

// Motif « DNN - Titre » (disque + piste sur 3 chiffres)
bool isDnn(const std::string& normalized) {
    return std::regex_match(normalized, re("fileDnn"));
}

FileInfo parseFileName(const std::string& rawStem, bool dnnAllowed) {
    FileInfo info;
    const std::string name = normalizeName(rawStem, &info.year);
    std::smatch m;
    if (std::regex_match(name, m, re("fileTrackArtistTitle"))) {
        info.track = toInt(m[1]);
        info.artist = trim(m[2].str());
        info.title = trim(m[3].str());
    } else if (std::regex_match(name, m, re("fileDiscTrack"))) {
        info.disc = toInt(m[1]);
        info.track = toInt(m[2]);
        info.title = trim(m[3].str());
    } else if (dnnAllowed && std::regex_match(name, m, re("fileDnn"))) {
        info.disc = toInt(m[1]);
        info.track = toInt(m[2]);
        info.title = trim(m[3].str());
    } else if (std::regex_match(name, m, re("fileTrackTitle"))) {
        info.track = toInt(m[1]);
        info.title = trim(m[2].str());
    } else if (std::regex_match(name, m, re("fileArtistTitle")) &&
               !allDigits(trim(m[1].str()))) {
        info.artist = trim(m[1].str());
        info.title = trim(m[2].str());
    } else {
        info.title = name;
    }
    return info;
}

bool isAcronym(const std::string& text) {
    // « R.E.M. », « U.S.A » : chaque segment entre les points est une lettre
    size_t begin = 0;
    int segments = 0;
    while (begin < text.size()) {
        const size_t end = text.find('.', begin);
        const size_t stop = end == std::string::npos ? text.size() : end;
        if (stop - begin > 1) {
            return false;
        }
        if (stop > begin) {
            ++segments;
        }
        if (end == std::string::npos) {
            break;
        }
        begin = end + 1;
    }
    return segments >= 2;
}

struct Prepared {
    size_t index{0};
    std::string dir;
    std::string albumDir;
    int folderDisc{0};
    bool hasFolder{false};
    FolderInfo folder;
    std::string folderArtist;   // artiste tiré du dossier (motif, sinon grand-parent)
    FileInfo file;
    std::string stem;
    ResolvedTrack out;
};

void setText(TextField& field, const std::string& value, Source source, int confidence) {
    field.value = value;
    field.source = source;
    field.confidence = confidence;
}

void setNumber(NumberField& field, int value, Source source, int confidence) {
    field.value = value;
    field.source = source;
    field.confidence = confidence;
}

} // namespace

std::string parentDir(const std::string& relPath) {
    const size_t slash = relPath.rfind('/');
    return slash == std::string::npos ? std::string() : relPath.substr(0, slash);
}

std::string fileName(const std::string& relPath) {
    const size_t slash = relPath.rfind('/');
    return slash == std::string::npos ? relPath : relPath.substr(slash + 1);
}

int discNumberOfFolder(const std::string& folderName) {
    std::string name = folderName.substr(0, kMaxNameBytes);
    std::replace(name.begin(), name.end(), '_', ' ');
    std::smatch m;
    const std::string trimmed = trim(name);
    if (std::regex_match(trimmed, m, re("disc"))) {
        return toInt(m[1]);
    }
    return 0;
}

std::string albumDirOf(const std::string& dir) {
    const std::vector<std::string> parts = split(dir);
    if (!parts.empty() && discNumberOfFolder(parts.back()) > 0) {
        return join(parts, parts.size() - 1);
    }
    return join(parts, parts.size());
}

std::string normalizeName(const std::string& name, int* year) {
    std::string text = name.substr(0, kMaxNameBytes);
    if (year) {
        *year = 0;
    }
    std::replace(text.begin(), text.end(), '_', ' ');
    text = std::regex_replace(text, re("bracket"), " ");
    std::smatch m;
    if (std::regex_search(text, m, re("year"))) {
        if (year) {
            *year = toInt(m[1]);
        }
        text.erase(static_cast<size_t>(m.position(0)), static_cast<size_t>(m.length(0)));
    }
    if (text.find(' ') == std::string::npos && !isAcronym(text)) {
        std::replace(text.begin(), text.end(), '.', ' ');
    }
    // Espaces multiples, début et fin
    std::string out;
    bool space = true;
    for (const char c : text) {
        if (c == ' ' || c == '\t') {
            if (!space) {
                out.push_back(' ');
            }
            space = true;
        } else {
            out.push_back(c);
            space = false;
        }
    }
    while (!out.empty() && (out.back() == ' ')) {
        out.pop_back();
    }
    while (out.size() >= 2 && out.compare(out.size() - 2, 2, " -") == 0) {
        out.erase(out.size() - 2);
        while (!out.empty() && out.back() == ' ') {
            out.pop_back();
        }
    }
    return out;
}

std::vector<ResolvedTrack> resolveTracks(const std::string& keyLabel,
                                         const std::vector<ResolverFile>& files) {
    std::vector<Prepared> items(files.size());

    // Fichiers par dossier qui suivent le motif « DNN - Titre » (P6)
    std::map<std::string, int> dnnCount;
    for (const ResolverFile& file : files) {
        const std::string name = normalizeName(limitText(stem(fileName(file.relPath))));
        if (isDnn(name)) {
            ++dnnCount[parentDir(file.relPath)];
        }
    }

    std::map<std::string, FolderInfo> folderCache;
    for (size_t i = 0; i < files.size(); ++i) {
        Prepared& p = items[i];
        const ResolverFile& file = files[i];
        p.index = i;
        p.dir = parentDir(file.relPath);
        p.albumDir = albumDirOf(p.dir);
        const std::vector<std::string> dirParts = split(p.dir);
        if (!dirParts.empty()) {
            p.folderDisc = discNumberOfFolder(dirParts.back());
        }
        const std::vector<std::string> albumParts = split(p.albumDir);
        p.hasFolder = !albumParts.empty();
        if (p.hasFolder) {
            auto found = folderCache.find(p.albumDir);
            if (found == folderCache.end()) {
                found = folderCache.emplace(p.albumDir, parseFolderName(limitText(albumParts.back()))).first;
            }
            p.folder = found->second;
            if (!p.folder.artist.empty()) {
                p.folderArtist = p.folder.artist;
            } else if (albumParts.size() >= 2) {
                p.folderArtist = normalizeName(limitText(albumParts[albumParts.size() - 2]));
            }
        }
        p.stem = limitText(stem(fileName(file.relPath)));
        const auto dnn = dnnCount.find(p.dir);
        p.file = parseFileName(p.stem, dnn != dnnCount.end() && dnn->second >= 2);

        ResolvedTrack& out = p.out;
        out.relPath = file.relPath;
        out.albumDir = p.albumDir;
        out.duration = file.tags.duration;
        const RawTags& tags = file.tags;

        // Titre : étiquette, nom du fichier, nom du fichier sans extension
        if (!tags.title.empty()) {
            setText(out.title, tags.title, Source::Tag, kConfidenceTag);
        } else if (!p.file.title.empty()) {
            setText(out.title, p.file.title, Source::File, kConfidenceFile);
        } else {
            setText(out.title, p.stem, Source::Fallback, 0);
        }
        // Artiste de la piste
        if (!tags.artist.empty()) {
            setText(out.artist, tags.artist, Source::Tag, kConfidenceTag);
        } else if (!p.folderArtist.empty()) {
            setText(out.artist, p.folderArtist, Source::Folder, kConfidenceFolder);
        } else if (!p.file.artist.empty()) {
            setText(out.artist, p.file.artist, Source::File, kConfidenceFile);
        } else {
            setText(out.artist, kUnknownArtist, Source::Fallback, 0);
        }
        // Album : le nom du dossier, à la racine celui de la clé
        if (!tags.album.empty()) {
            setText(out.album, tags.album, Source::Tag, kConfidenceTag);
        } else if (p.hasFolder && !p.folder.album.empty()) {
            setText(out.album, p.folder.album, Source::Folder, kConfidenceFolder);
        } else {
            setText(out.album, keyLabel, Source::Fallback, 0);
        }
        if (!tags.genre.empty()) {
            setText(out.genre, tags.genre, Source::Tag, kConfidenceTag);
        }
        // Numéros : le dossier ne donne ni numéro de piste
        if (tags.track > 0) {
            setNumber(out.track, tags.track, Source::Tag, kConfidenceTag);
        } else if (p.file.track > 0) {
            setNumber(out.track, p.file.track, Source::File, kConfidenceFile);
        }
        if (tags.disc > 0) {
            setNumber(out.disc, tags.disc, Source::Tag, kConfidenceTag);
        } else if (p.folderDisc > 0) {
            setNumber(out.disc, p.folderDisc, Source::Folder, kConfidenceFolder);
        } else if (p.file.disc > 0) {
            setNumber(out.disc, p.file.disc, Source::File, kConfidenceFile);
        }
        if (tags.year > 0) {
            setNumber(out.year, tags.year, Source::Tag, kConfidenceTag);
        } else if (p.hasFolder && p.folder.year > 0) {
            setNumber(out.year, p.folder.year, Source::Folder, kConfidenceFolder);
        } else if (p.file.year > 0) {
            setNumber(out.year, p.file.year, Source::File, kConfidenceFile);
        }
    }

    // Cohérence d'album (EF-ID-06) : pistes d'un même dossier d'album et du même
    // album
    std::map<std::pair<std::string, std::string>, std::vector<size_t>> groups;
    for (const Prepared& p : items) {
        groups[{p.albumDir, foldKey(p.out.album.value)}].push_back(p.index);
    }
    for (const auto& [id, members] : groups) {
        (void)id;
        // Artiste de l'album donné par étiquette dans le groupe
        std::map<std::string, int> taggedAlbumArtists;
        std::string taggedValue;
        int taggedBest = 0;
        for (const size_t i : members) {
            const std::string& value = files[i].tags.albumArtist;
            if (!value.empty() && ++taggedAlbumArtists[value] > taggedBest) {
                taggedBest = taggedAlbumArtists[value];
                taggedValue = value;
            }
        }
        std::set<std::string> artists;            // sans « Artiste inconnu »
        for (const size_t i : members) {
            const TextField& artist = items[i].out.artist;
            if (files[i].tags.albumArtist.empty() && artist.source != Source::Fallback) {
                artists.insert(foldKey(artist.value));
            }
        }
        // Année : celle de la majorité des pistes, pour que l'album ne se
        // disperse pas dans le tri
        std::map<int, int> years;
        int bestYear = 0;
        int bestCount = 0;
        for (const size_t i : members) {
            const int year = items[i].out.year.value;
            if (year > 0 && ++years[year] > bestCount) {
                bestCount = years[year];
                bestYear = year;
            }
        }
        for (const size_t i : members) {
            ResolvedTrack& out = items[i].out;
            const RawTags& tags = files[i].tags;
            if (!tags.albumArtist.empty()) {
                setText(out.albumArtist, tags.albumArtist, Source::Tag, kConfidenceTag);
            } else if (!taggedValue.empty()) {
                setText(out.albumArtist, taggedValue, Source::Coherence, kConfidenceCoherence);
            } else if (artists.size() >= 2) {
                setText(out.albumArtist, kVariousArtists, Source::Coherence,
                        kConfidenceCoherence);
            } else {
                out.albumArtist = out.artist;
                if (out.albumArtist.source == Source::Fallback) {
                    // Les autres pistes de l'album peuvent connaître l'artiste
                    for (const size_t j : members) {
                        if (items[j].out.artist.source != Source::Fallback) {
                            out.albumArtist = items[j].out.artist;
                            break;
                        }
                    }
                }
            }
            if (bestYear > 0 && out.year.value == 0) {
                setNumber(out.year, bestYear, Source::Coherence, kConfidenceCoherence);
            }
        }
    }

    std::vector<ResolvedTrack> result;
    result.reserve(items.size());
    for (Prepared& p : items) {
        result.push_back(std::move(p.out));
    }
    return result;
}

std::string albumKeyOf(const ResolvedTrack& track) {
    return foldKey(track.albumArtist.value) + '\x1f' + foldKey(track.album.value) + '\x1f' +
           track.albumDir;
}

bool trackLess(const ResolvedTrack& a, const ResolvedTrack& b) {
    int cmp = naturalCompare(sortKey(a.albumArtist.value), sortKey(b.albumArtist.value));
    if (cmp != 0) {
        return cmp < 0;
    }
    const int yearA = a.year.value > 0 ? a.year.value : 100000;
    const int yearB = b.year.value > 0 ? b.year.value : 100000;
    if (yearA != yearB) {
        return yearA < yearB;
    }
    cmp = naturalCompare(sortKey(a.album.value), sortKey(b.album.value));
    if (cmp != 0) {
        return cmp < 0;
    }
    if (a.albumDir != b.albumDir) {
        return a.albumDir < b.albumDir;
    }
    const int discA = a.disc.value > 0 ? a.disc.value : 1;
    const int discB = b.disc.value > 0 ? b.disc.value : 1;
    if (discA != discB) {
        return discA < discB;
    }
    const int trackA = a.track.value > 0 ? a.track.value : 100000;
    const int trackB = b.track.value > 0 ? b.track.value : 100000;
    if (trackA != trackB) {
        return trackA < trackB;
    }
    cmp = naturalCompare(foldKey(fileName(a.relPath)), foldKey(fileName(b.relPath)));
    if (cmp != 0) {
        return cmp < 0;
    }
    return a.relPath < b.relPath;
}

} // namespace cdpusb
