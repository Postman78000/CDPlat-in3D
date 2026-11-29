#include "MusicBrainzClient.hpp"
#include "Debug.hpp"
#include <openssl/sha.h>
#include <discid/discid.h>
#include <musicbrainz5/mb5_c.h>
#include <cstring>
#include <cstdio>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <ctime>
#include <unistd.h>
#include <regex>
#include <sys/stat.h>
#include <sys/types.h>
#include <cerrno>
#include <dirent.h>

// Table Base64 MusicBrainz (utilise ._- au lieu de +/=)
static const char base64_chars_mb[] = 
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._";

MusicBrainzClient::MusicBrainzClient() {
    // Initialization (no longer need CURL)
}

MusicBrainzClient::~MusicBrainzClient() {
    // Cleanup (no longer need CURL)
}

std::string MusicBrainzClient::base64EncodeMusicBrainz(const unsigned char* data, size_t len) {
    std::string ret;
    int i = 0;
    unsigned char char_array_3[3];
    unsigned char char_array_4[4];
    
    while (len--) {
        char_array_3[i++] = *(data++);
        if (i == 3) {
            char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
            char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
            char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
            char_array_4[3] = char_array_3[2] & 0x3f;
            
            for(i = 0; i < 4; i++)
                ret += base64_chars_mb[char_array_4[i]];
            i = 0;
        }
    }
    
    if (i) {
        for(int j = i; j < 3; j++)
            char_array_3[j] = '\0';
        
        char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
        char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
        char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
        
        for (int j = 0; j < i + 1; j++)
            ret += base64_chars_mb[char_array_4[j]];
        
        // MusicBrainz utilise '-' pour le padding au lieu de '='
        while(i++ < 3)
            ret += '-';
    }
    
    return ret;
}

std::string MusicBrainzClient::calculateDiscId(int first_track, int last_track,
                                               const std::vector<int>& track_offsets,
                                               int leadout_offset) {
    // Essayer d'utiliser libdiscid pour calculer le Disc ID
    DiscId *disc = discid_new();
    if (disc != NULL) {
        // Convertir le vecteur en tableau C pour libdiscid
        int *offsets = new int[track_offsets.size()];
        for (size_t i = 0; i < track_offsets.size(); ++i) {
            offsets[i] = track_offsets[i];
        }
        
        // Ajouter les offsets de pistes
        if (discid_put(disc, first_track, last_track, offsets) != 0) {
            // Mettre à jour le calcul (dans les versions plus récentes c'est automatique)
            // discid_calc(disc) n'existe pas, c'est automatique après discid_put
            
            std::string disc_id = discid_get_id(disc);
            if (!disc_id.empty() && disc_id.length() == 28) {
                // INFO_PRINT("Disc ID calculé avec libdiscid: %s\n", disc_id.c_str());
                delete[] offsets;
                discid_free(disc);
                return disc_id;
            }
        }
        
        delete[] offsets;
        discid_free(disc);
    }
    
    // Fallback: utiliser SHA1 manuel
    // ERROR_PRINT("Fallback to manual SHA1 calculation for Disc ID\n");
    
    // Construction de la chaîne à hasher selon la spec MusicBrainz
    std::ostringstream oss;
    
    // Premier numéro de piste (1 octet en hex ASCII)
    oss << std::uppercase << std::setfill('0') << std::setw(2) << std::hex << first_track;
    
    // Dernier numéro de piste (1 octet en hex ASCII)
    oss << std::uppercase << std::setfill('0') << std::setw(2) << std::hex << last_track;
    
    // Offset du lead-out (4 octets en hex ASCII)
    oss << std::uppercase << std::setfill('0') << std::setw(8) << std::hex << leadout_offset;
    
    // Offsets des 99 pistes (ou 0 si pas de piste)
    for (int i = 0; i < 99; i++) {
        if (i < static_cast<int>(track_offsets.size())) {
            oss << std::uppercase << std::setfill('0') << std::setw(8) << std::hex << track_offsets[i];
        } else {
            oss << "00000000";
        }
    }
    
    std::string toc_string = oss.str();
    DEBUG_PRINT("MusicBrainz TOC string: %s\n", toc_string.c_str());
    
    // Calcul du SHA-1
    unsigned char sha1_digest[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(toc_string.c_str()), 
         toc_string.length(), sha1_digest);
    
    // Encodage en Base64 MusicBrainz
    std::string disc_id = base64EncodeMusicBrainz(sha1_digest, SHA_DIGEST_LENGTH);
    DEBUG_PRINT("MusicBrainz Disc ID (SHA1): %s\n", disc_id.c_str());
    
    return disc_id;
}

// Cache MusicBrainz par Disc ID (JSON)
static std::string getMbCacheDir() {
    const char* home = getenv("HOME");
    if (!home || home[0] == '\0') {
        home = "/tmp";
    }
    return std::string(home) + "/.cache/interface-lcd";
}

static std::string getMbCachePath(const std::string& discId) {
    return getMbCacheDir() + "/musicbrainz_" + discId + ".json";
}

static bool copyFileContents(const std::string& src, const std::string& dst) {
    std::ifstream in(src, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << in.rdbuf();
    return out.good();
}

static void migrateLegacyMbCache(const std::string& newDir) {
    const std::string legacyDir = "./.cache";
    struct stat st = {};
    if (stat(legacyDir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        return;
    }

    DIR* dir = opendir(legacyDir.c_str());
    if (!dir) {
        return;
    }

    dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        if (strncmp(entry->d_name, "musicbrainz_", 12) != 0) {
            continue;
        }
        const std::string srcPath = legacyDir + "/" + entry->d_name;
        const std::string dstPath = newDir + "/" + entry->d_name;
        if (stat(srcPath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }
        if (rename(srcPath.c_str(), dstPath.c_str()) != 0) {
            if (copyFileContents(srcPath, dstPath)) {
                unlink(srcPath.c_str());
            }
        }
    }

    closedir(dir);
}

static void ensureMbCacheDir() {
    const std::string cacheDir = getMbCacheDir();
    const std::string parentDir = cacheDir.substr(0, cacheDir.rfind('/'));
    if (mkdir(parentDir.c_str(), 0755) != 0 && errno != EEXIST) {
        return;
    }
    if (mkdir(cacheDir.c_str(), 0700) != 0 && errno != EEXIST) {
        return;
    }
    migrateLegacyMbCache(cacheDir);
}

static std::string jsonEscape(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (char c : input) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

static std::string jsonUnescape(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '\\' && i + 1 < input.size()) {
            char n = input[++i];
            switch (n) {
                case '\\': out += '\\'; break;
                case '"': out += '"'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: out += n; break;
            }
        } else {
            out += c;
        }
    }
    return out;
}

bool MusicBrainzClient::loadFromCache(const std::string& discId, MusicBrainzDiscInfo& info) {
    if (discId.empty()) {
        return false;
    }

    const std::string cachePath = getMbCachePath(discId);
    std::ifstream in(cachePath);
    if (!in.is_open()) {
        return false;
    }

    std::ostringstream oss;
    oss << in.rdbuf();
    const std::string content = oss.str();

    std::smatch match;
    std::regex artistRegex(R"REGEX("artist"\s*:\s*"([^"]*)")REGEX");
    std::regex albumRegex(R"REGEX("album"\s*:\s*"([^"]*)")REGEX");
    std::regex discRegex(R"REGEX("discid"\s*:\s*"([^"]*)")REGEX");
    std::regex mbidRegex(R"REGEX("musicbrainzid"\s*:\s*"([^"]*)")REGEX");
    std::regex releaseRegex(R"REGEX("releaseid"\s*:\s*"([^"]*)")REGEX");
    std::regex tracksRegex(R"REGEX("tracks"\s*:\s*\[([\s\S]*?)\])REGEX");

    if (std::regex_search(content, match, discRegex)) {
        info.discId = jsonUnescape(match[1].str());
    } else {
        info.discId = discId;
    }

    if (std::regex_search(content, match, artistRegex)) {
        info.artist = jsonUnescape(match[1].str());
    }
    if (std::regex_search(content, match, albumRegex)) {
        info.album = jsonUnescape(match[1].str());
    }
    if (std::regex_search(content, match, mbidRegex)) {
        info.discId = jsonUnescape(match[1].str());
    }
    if (std::regex_search(content, match, releaseRegex)) {
        info.releaseId = jsonUnescape(match[1].str());
    }

    info.trackTitles.clear();
    if (std::regex_search(content, match, tracksRegex)) {
        std::string tracksBody = match[1].str();
        std::regex itemRegex(R"REGEX("([^"]*)")REGEX");
        auto it = std::sregex_iterator(tracksBody.begin(), tracksBody.end(), itemRegex);
        auto end = std::sregex_iterator();
        for (; it != end; ++it) {
            std::string title = jsonUnescape((*it)[1].str());
            if (!title.empty()) {
                info.trackTitles.push_back(title);
            }
        }
    }

    if (!info.artist.empty() || !info.album.empty() || !info.trackTitles.empty() || !info.releaseId.empty()) {
        info.found = true;
        // INFO_PRINT("MusicBrainz cache hit for Disc ID: %s\n", discId.c_str());
        return true;
    }

    return false;
}

void MusicBrainzClient::saveToCache(const MusicBrainzDiscInfo& info) {
    if (!info.found || info.discId.empty()) {
        return;
    }

    ensureMbCacheDir();

    const std::string cachePath = getMbCachePath(info.discId);
    std::ofstream out(cachePath, std::ios::trunc);
    if (!out.is_open()) {
        ERROR_PRINT("Unable to open cache file %s for writing\n", cachePath.c_str());
        return;
    }

    out << "{\n";
    out << "  \"discid\": \"" << jsonEscape(info.discId) << "\",\n";
    out << "  \"musicbrainzid\": \"" << jsonEscape(info.discId) << "\",\n";
    out << "  \"releaseid\": \"" << jsonEscape(info.releaseId) << "\",\n";
    out << "  \"artist\": \"" << jsonEscape(info.artist) << "\",\n";
    out << "  \"album\": \"" << jsonEscape(info.album) << "\",\n";
    out << "  \"tracks\": [";
    for (size_t i = 0; i < info.trackTitles.size(); ++i) {
        out << "\"" << jsonEscape(info.trackTitles[i]) << "\"";
        if (i + 1 < info.trackTitles.size()) {
            out << ", ";
        }
    }
    out << "]\n";
    out << "}\n";
}

MusicBrainzDiscInfo MusicBrainzClient::queryDiscInfo(const std::string& discId) {
    MusicBrainzDiscInfo info;
    info.discId = discId;
    info.found = false;

    if (loadFromCache(discId, info)) {
        // INFO_PRINT("Using cached MusicBrainz data for Disc ID: %s\n", discId.c_str());
        return info;
    }
    
    // INFO_PRINT("Querying MusicBrainz using libmusicbrainz5 for Disc ID: %s\n", discId.c_str());
    
    // Créer une requête MusicBrainz avec l'API C
    Mb5Query Query = mb5_query_new("CDPlayer-InterfaceLCD/1.0", NULL, 0);
    if (!Query) {
        ERROR_PRINT("Failed to create MusicBrainz query object\n");
        return info;
    }
    
    // Paramètres pour la requête
    char ParamNameInc[] = "inc";
    char ParamValueInc[] = "artist-credits recordings";
    char *ParamNames[] = { ParamNameInc };
    char *ParamValues[] = { ParamValueInc };
    
    // Récupérer les métadonnées du disque
    Mb5Metadata Metadata = mb5_query_query(Query, "discid", discId.c_str(), "", 
                                          1, ParamNames, ParamValues);
    
    if (!Metadata) {
        char ErrorMessage[256];
        mb5_query_get_lasterrormessage(Query, ErrorMessage, sizeof(ErrorMessage));
        ERROR_PRINT("MusicBrainz query failed: %s\n", ErrorMessage);
        mb5_query_delete(Query);
        return info;
    }
    
    // Récupérer le disc depuis les métadonnées
    Mb5Disc Disc = mb5_metadata_get_disc(Metadata);
    if (!Disc) {
        ERROR_PRINT("No disc data in MusicBrainz response\n");
        mb5_metadata_delete(Metadata);
        mb5_query_delete(Query);
        return info;
    }
    
    // Récupérer la liste de releases
    Mb5ReleaseList ReleaseList = mb5_disc_get_releaselist(Disc);
    if (!ReleaseList) {
        // INFO_PRINT("No releases found for this disc\n");
        mb5_metadata_delete(Metadata);
        mb5_query_delete(Query);
        return info;
    }
    
    int release_count = mb5_release_list_size(ReleaseList);
    // INFO_PRINT("Found %d release(s) for disc ID: %s\n", release_count, discId.c_str());
    
    if (release_count == 0) {
        // INFO_PRINT("No releases found for this disc\n", discId.c_str());
        mb5_metadata_delete(Metadata);
        mb5_query_delete(Query);
        return info;
    }
    
    // Prendre le premier release
    Mb5Release Release = mb5_release_list_item(ReleaseList, 0);
    if (!Release) {
        ERROR_PRINT("Failed to get first release\n");
        mb5_metadata_delete(Metadata);
        mb5_query_delete(Query);
        return info;
    }
    
    info.found = true;
    
    // 1. Récupérer le titre de l'album
    char title_buf[512];
    mb5_release_get_title(Release, title_buf, sizeof(title_buf));
    info.album = std::string(title_buf);
    // INFO_PRINT("Album: %s\n", info.album.c_str());
    
    // 2. Récupérer l'ID de release pour la cover art
    char release_id[40];
    mb5_release_get_id(Release, release_id, sizeof(release_id));
    info.releaseId = std::string(release_id);
    
    // 3. Récupérer le nom de l'artiste principal
    Mb5ArtistCredit ArtistCredit = mb5_release_get_artistcredit(Release);
    if (ArtistCredit) {
        Mb5NameCreditList NameCreditList = mb5_artistcredit_get_namecreditlist(ArtistCredit);
        if (NameCreditList && mb5_namecredit_list_size(NameCreditList) > 0) {
            Mb5NameCredit NameCredit = mb5_namecredit_list_item(NameCreditList, 0);
            if (NameCredit) {
                Mb5Artist Artist = mb5_namecredit_get_artist(NameCredit);
                if (Artist) {
                    char artist_buf[512];
                    mb5_artist_get_name(Artist, artist_buf, sizeof(artist_buf));
                    info.artist = std::string(artist_buf);
                    // INFO_PRINT("Artist: %s\n", info.artist.c_str());
                }
            }
        }
    }
    
    // 4. Récupérer les titres des pistes du premier média
    Mb5MediumList MediumList = mb5_release_get_mediumlist(Release);
    if (MediumList) {
        int media_count = mb5_medium_list_size(MediumList);
        // INFO_PRINT("Found %d media\n", media_count);
        
        if (media_count > 0) {
            Mb5Medium Medium = mb5_medium_list_item(MediumList, 0);
            if (Medium) {
                Mb5TrackList TrackList = mb5_medium_get_tracklist(Medium);
                if (TrackList) {
                    int track_count = mb5_track_list_size(TrackList);
                    // INFO_PRINT("Found %d tracks in first media\n", track_count);
                    
                    for (int i = 0; i < track_count; ++i) {
                        Mb5Track Track = mb5_track_list_item(TrackList, i);
                        if (Track) {
                            Mb5Recording Recording = mb5_track_get_recording(Track);
                            if (Recording) {
                                char track_title[512];
                                mb5_recording_get_title(Recording, track_title, sizeof(track_title));
                                info.trackTitles.push_back(std::string(track_title));
                                DEBUG_PRINT("Track %d: %s\n", i + 1, track_title);
                            }
                        }
                    }
                }
            }
        }
    }
    
    // Logs des résultats
    if (info.found && (!info.artist.empty() || !info.album.empty())) {
        // INFO_PRINT("═══════════════════════════════════════════════════════════════\n");
        // INFO_PRINT("✓ MusicBrainz Info Retrieved Successfully (libmusicbrainz5)\n");
        // INFO_PRINT("═══════════════════════════════════════════════════════════════\n");
        // INFO_PRINT("Artist: %s\n", info.artist.c_str());
        // INFO_PRINT("Album:  %s\n", info.album.c_str());
        if (!info.trackTitles.empty()) {
            // INFO_PRINT("Tracks (%zu):\n", info.trackTitles.size());
            for (size_t i = 0; i < info.trackTitles.size(); ++i) {
                // INFO_PRINT("  %2zu. %s\n", i + 1, info.trackTitles[i].c_str());
            }
        }
        // INFO_PRINT("═══════════════════════════════════════════════════════════════\n");
    } else {
        // INFO_PRINT("No complete MusicBrainz metadata found for Disc ID: %s\n", discId.c_str());
        info.found = false;
    }
    
    // Cleanup
    mb5_metadata_delete(Metadata);
    mb5_query_delete(Query);

    if (info.found) {
        saveToCache(info);
    }
    
    return info;
}

/**
 * Récupère les cover art pour un release ID via l'API Cover Art Archive
 * Utilise libcoverart pour récupérer les images
 */
std::vector<std::string> MusicBrainzClient::getCoverArt(const std::string& releaseId) {
    std::vector<std::string> coverUrls;
    
    if (releaseId.empty()) {
        ERROR_PRINT("Cannot get cover art: empty release ID\n");
        return coverUrls;
    }
    
    // INFO_PRINT("Attempting to fetch cover art for release ID: %s\n", releaseId.c_str());
    
    // Construire l'URL directe de la Cover Art Archive
    // Format: https://coverartarchive.org/release/{releaseId}/front
    std::string api_url = "https://coverartarchive.org/release/" + releaseId + "/front";
    
    // La cover art URL est disponible via l'API MusicBrainz
    // Pour l'instant, on retourne simplement l'URL de la Cover Art Archive
    coverUrls.push_back(api_url);
    // INFO_PRINT("Cover art URL: %s\n", api_url.c_str());
    
    return coverUrls;
}
