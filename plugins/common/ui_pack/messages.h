#pragma once

// Textes de l'interface et du journal (EF-TXT-01 à EF-TXT-09). Les textes viennent de
// messages/<langue>.json du pack d'interface ; la langue est choisie à l'ouverture du service
// partagé : --lang, CDPLAT_IN3D_LANG, réglage d'installation, langue du système, langue par défaut du
// manifeste. Une clé absente de la langue choisie est prise dans le français.

#include <map>
#include <string>

namespace cdpack {

using MessageParams = std::map<std::string, std::string>;

// Source de textes injectée dans les contrôleurs partagés avec le web 2D (EF-TXT-09) : ils ne
// touchent pas au service de ressources
class MessageSource {
public:
    virtual ~MessageSource() = default;
    virtual std::string message(const std::string& key, const MessageParams& params = {}) const = 0;
};

// Source branchée sur le pack d'interface partagé
const MessageSource& packMessages();

// Texte d'une clé ; « [clé] » si elle est inconnue
std::string text(const std::string& key, const MessageParams& params = {});

// Ligne de journal traduite (EF-TXT-07) : clé « journal.<zone>.<sens> ». Sans pack, la clé
std::string journalText(const std::string& key, const MessageParams& params = {});
// Écrit la ligne sur la sortie d'erreur
void journal(const std::string& key, const MessageParams& params = {});

// Langue demandée en ligne de commande (--lang), avant la première ouverture du service
void setPreferredLanguage(const std::string& code);
const std::string& preferredLanguage();
// Langue du système (« fr », « en-US »…) ; vide si inconnue
std::string systemLanguage();
// Langue du réglage d'installation (fichier « langue » : langue.txt à côté de l'exécutable sous
// Windows, /etc/cdplat-in3d/langue sous Linux) ; vide si absent
std::string installedLanguage();

// Remplace tous les textes (tests, essai d'une traduction) ; false : JSON invalide, rien n'est changé.
// Les clés absentes restent telles quelles
bool overrideMessages(const std::string& json, std::string& error);
void clearMessageOverride();

} // namespace cdpack
