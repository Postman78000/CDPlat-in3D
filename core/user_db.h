#pragma once

// Base SQLite unique de l'utilisateur (issue #26) : informations des CD audio, bibliothèque et
// reprises du lecteur USB, webradios mémorisées, index des pochettes. Un seul fichier, dans le
// dossier de données persistant (`userDbFile()`), conservé à la désinstallation.
//
// Chaque appareil ouvre sa propre connexion sur ce fichier (WAL et délai d'attente : plusieurs
// fils et plusieurs appareils du même processus l'utilisent sans se gêner) et ne connaît que ses
// tables. Ce module ne contient aucune table : chaque domaine déclare la sienne (`ensureDomain`)
// et la versionne séparément. Le format du fichier est dans `PRAGMA user_version`.
//
// Jamais depuis le fil de rendu ni le fil audio : les accès bloquent sur des entrées/sorties.

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

struct sqlite3;

namespace cdp {

class UserDb {
public:
    // Format du fichier (`PRAGMA user_version`). Plus grand : fichier d'une version plus récente
    static constexpr int kFormatVersion = 10;

    // Ouvre ou crée le fichier. Illisible : mis de côté (« .corrompue ») puis recréé. Plus récent
    // que le programme : ouvert en lecture seule, jamais modifié. `legacy` : ancienne base d'un
    // domaine, recopiée (sauvegarde SQLite) si `file` n'existe pas encore. nullptr : impossible,
    // `error` explique pourquoi
    static std::unique_ptr<UserDb> open(const std::filesystem::path& file, std::string& error,
                                        const std::filesystem::path& legacy = {});
    ~UserDb();
    UserDb(const UserDb&) = delete;
    UserDb& operator=(const UserDb&) = delete;

    sqlite3* handle() const { return db_; }
    const std::filesystem::path& file() const { return file_; }

    // Le fichier était illisible : mis de côté, recréé vide
    bool recreated() const { return recreated_; }
    // Le fichier vient d'une version plus récente du programme : lecture seule
    bool readOnly() const { return readOnly_; }
    // Le fichier vient d'être créé à partir de l'ancienne base `legacy`
    bool copiedFromLegacy() const { return copiedFromLegacy_; }
    // L'ancienne base existait mais n'a pas pu être recopiée (message), sinon vide
    const std::string& legacyError() const { return legacyError_; }

    bool exec(const char* sql);
    bool exec(const std::string& sql) { return exec(sql.c_str()); }

    // ---------------------------------------------------------------- domaines
    enum class Schema {
        Created,    // aucune donnée : tables créées
        Current,    // déjà à la version du programme
        Migrated,   // converti d'une version plus ancienne (sauvegarde faite avant)
        Newer,      // version plus récente que le programme : tables intactes, écritures refusées
        Failed
    };
    struct Domain {
        std::string name;                                   // « usb », « cd », « radio »…
        int version{1};                                     // version du schéma du domaine
        std::function<bool(UserDb&)> create;                // crée les tables (et leurs index)
        std::function<bool(UserDb&, int from)> migrate;     // convertit depuis `from`
        // Version d'un ancien fichier sans trace du domaine : 0 aucune donnée, -1 schéma inconnu
        std::function<int(UserDb&)> legacyVersion;
    };
    // Crée, convertit ou constate le schéma du domaine. Avant toute conversion, une copie du
    // fichier est faite (`<fichier>.avant-<domaine>-<version>`). Newer : la connexion refuse
    // ensuite toute écriture
    Schema ensureDomain(const Domain& domain, std::string& error);

    // ---------------------------------------------------------------- journal des imports
    // Une source (ancien fichier) n'est importée qu'une fois : l'import se fait dans une
    // transaction, puis `markImported` l'inscrit ; interrompu, il reprend au lancement suivant
    bool imported(const std::string& source);
    bool markImported(const std::string& source);

    // Copie cohérente du fichier (API de sauvegarde SQLite) : `<fichier>.<suffix>`
    bool backup(const std::string& suffix, std::string& error);

private:
    UserDb() = default;
    bool openFile(const std::filesystem::path& file, std::string& error, bool& corrupt);
    static bool copyDatabase(const std::filesystem::path& from, const std::filesystem::path& to,
                             std::string& error);
    int domainVersion(const std::string& name);
    bool setDomainVersion(const std::string& name, int version);
    void close();

    sqlite3* db_{nullptr};
    std::filesystem::path file_;
    bool recreated_{false};
    bool readOnly_{false};
    bool copiedFromLegacy_{false};
    std::string legacyError_;
};

} // namespace cdp
