#pragma once

// Textes de l'interface et du journal (EF-TXT-01 à EF-TXT-09). Les textes viennent de
// messages/<langue>.json du pack d'interface ; la langue est choisie à l'ouverture du service
// partagé : --lang, CDPLAT_IN3D_LANG, réglage d'installation, langue du système, langue par défaut du
// manifeste. Une clé absente de la langue choisie est prise dans le français.

#include <map>
#include <memory>
#include <string>
#include <vector>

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

// Texte d'un champ de mise en page : « @clé » donne le message de la clé, tout autre texte reste tel quel
std::string resolveText(const std::string& value);

// Ligne de journal traduite (EF-TXT-07) : clé « journal.<zone>.<sens> ». Sans pack, la clé
std::string journalText(const std::string& key, const MessageParams& params = {});
// Écrit la ligne sur la sortie d'erreur
void journal(const std::string& key, const MessageParams& params = {});

// Langue demandée par --lang : main la place dans CDPLAT_IN3D_LANG, que tous les modules lisent
const std::string& preferredLanguage();
// Langue du système (« fr », « en-US »…) ; vide si inconnue
std::string systemLanguage();
// Langue du réglage d'installation (fichier « langue » : langue.txt à côté de l'exécutable sous
// Windows, /etc/cdplat-in3d/langue sous Linux) ; vide si absent
std::string installedLanguage();

// Source branchée sur des fichiers de langue lus hors du pack (hôte web 2D, EF-TXT-09) : le texte de
// la langue choisie, sinon celui de la langue de référence (français)
std::shared_ptr<const MessageSource> makeJsonMessages(const std::string& languageJson,
                                                      const std::string& referenceJson);
// Source utilisée à la place du pack (nullptr : le pack d'interface)
void installMessageSource(std::shared_ptr<const MessageSource> source);
// Langue à servir parmi `available` : --lang, CDPLAT_IN3D_LANG, réglage d'installation, langue du
// système, puis `fallback`
std::string chooseLanguage(const std::vector<std::string>& available, const std::string& fallback);

// Remplace tous les textes (tests, essai d'une traduction) ; false : JSON invalide, rien n'est changé.
// Les clés absentes restent telles quelles
bool overrideMessages(const std::string& json, std::string& error);
void clearMessageOverride();

} // namespace cdpack
