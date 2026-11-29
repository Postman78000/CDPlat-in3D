#ifndef MUSICBRAINZ_CLIENT_HPP
#define MUSICBRAINZ_CLIENT_HPP

#include <string>
#include <vector>
#include <cdio/cdio.h>
#include <discid/discid.h>

struct MusicBrainzDiscInfo {
    std::string discId;           // MusicBrainz Disc ID (28 caractères Base64)
    std::string artist;           // Artiste
    std::string album;            // Nom de l'album
    std::vector<std::string> trackTitles;  // Titres des pistes
    std::string releaseId;        // MusicBrainz Release ID
    std::vector<std::string> coverArtUrls; // URLs des cover art
    bool found;                   // true si les infos ont été trouvées
    
    MusicBrainzDiscInfo() : found(false) {}
};

class MusicBrainzClient {
public:
    MusicBrainzClient();
    ~MusicBrainzClient();
    
    /**
     * Calcule le MusicBrainz Disc ID à partir de la TOC du CD
     * Utilise libdiscid pour le calcul du Disc ID
     * 
     * @param first_track Numéro de la première piste
     * @param last_track Numéro de la dernière piste
     * @param track_offsets Tableau des offsets des pistes (en secteurs + 150)
     * @param leadout_offset Offset du lead-out (en secteurs + 150)
     * @return Le Disc ID au format MusicBrainz (28 caractères)
     */
    std::string calculateDiscId(int first_track, int last_track,
                                const std::vector<int>& track_offsets,
                                int leadout_offset);
    
    /**
     * Interroge l'API MusicBrainz pour obtenir les informations du disque
     * Utilise libmusicbrainz5 pour les requêtes
     * 
     * @param discId Le Disc ID MusicBrainz
     * @return Les informations du disque (artist, album, tracks)
     */
    MusicBrainzDiscInfo queryDiscInfo(const std::string& discId);
    
    /**
     * Récupère les cover art pour un release ID
     * Utilise libcoverart pour récupérer les images
     * 
     * @param releaseId Le Release ID MusicBrainz
     * @return Les URLs des cover art
     */
    std::vector<std::string> getCoverArt(const std::string& releaseId);
    
private:
    // Encode en Base64 MusicBrainz (utilise ._- au lieu de +/=)
    std::string base64EncodeMusicBrainz(const unsigned char* data, size_t len);
    
    // Callback pour libcurl
    static size_t writeCallback(void* contents, size_t size, size_t nmemb, void* userp);
    
    // Gestion du cache
    bool loadFromCache(const std::string& discId, MusicBrainzDiscInfo& info);
    void saveToCache(const MusicBrainzDiscInfo& info);
};

#endif // MUSICBRAINZ_CLIENT_HPP
