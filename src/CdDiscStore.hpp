#ifndef CD_DISC_STORE_HPP
#define CD_DISC_STORE_HPP

// Informations des CD audio dans la base unique de l'utilisateur (issue #26, domaine « cd ») :
// cache permanent des réponses de MusicBrainz, par identifiant de disque. Remplace les fichiers
// `musicbrainz_<discid>.json` du dossier de cache, qui sont importés une fois au premier
// lancement (ils restent en place). N'utilise que les tables « cd_* » ; ne dépend ni du lecteur
// USB ni du tuner.

#include "MusicBrainzClient.hpp"

#include <filesystem>
#include <string>

namespace cdp {

class UserDb;

class CdDiscStore {
public:
    // Lit le disque ; false s'il est inconnu ou sans contenu
    static bool load(const std::string& discId, MusicBrainzDiscInfo& info);
    // Écrit ou remplace le disque (ignoré si `info.found` est faux)
    static void save(const MusicBrainzDiscInfo& info);

    // Ferme la connexion du processus (arrêt du programme, tests qui effacent leur dossier) ;
    // elle se rouvre à la demande
    static void close();

    // Importe les `musicbrainz_*.json` de `directory` ; un fichier illisible est ignoré.
    // Retourne le nombre de disques ajoutés, -1 si l'écriture a échoué (rien n'est alors inscrit
    // au journal : l'import reprend au lancement suivant)
    static int importLegacy(UserDb& db, const std::filesystem::path& directory);
};

} // namespace cdp

#endif // CD_DISC_STORE_HPP
