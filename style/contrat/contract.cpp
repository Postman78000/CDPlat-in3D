#include "contract.h"

#include <algorithm>

namespace cdpstyle {

const std::vector<FieldSpec>& fieldCatalog() {
    using T = FieldType;
    static const std::vector<FieldSpec> fields = {
        {"source", T::Text},      {"marche", T::Flag},       {"etat", T::Text},
        {"etat_texte", T::Text},  {"surtitre", T::Text},     {"principal", T::Text},
        {"titre", T::Text},       {"album", T::Text},        {"annee", T::Text},
        {"genre", T::Text},       {"label", T::Text},        {"precedent_titre", T::Text},
        {"numero", T::Number},    {"total", T::Number},      {"temps", T::Text},
        {"duree", T::Text},       {"reste", T::Text},        {"progression", T::Number},
        {"direct", T::Flag},      {"tampon", T::Number},     {"suivant", T::Text},
        {"format", T::Text},      {"replaygain", T::Text},   {"volume", T::Number},
        {"muet", T::Flag},        {"bluetooth", T::Flag},    {"wifi", T::Flag},         {"wifi1", T::Flag},
        {"wifi2", T::Flag},       {"wifi3", T::Flag},    {"niveau_g", T::Number},
        {"niveau_d", T::Number},  {"liste.info", T::Text},   {"cadran.position", T::Number},
        {"reseau", T::Number},    {"qualite", T::Number},    {"memorisee", T::Flag},
        {"aleatoire", T::Number}, {"repetition", T::Number}, {"message", T::Text},    {"duree_totale", T::Text},
    };
    return fields;
}

const std::vector<std::string>& commandCatalog() {
    static const std::vector<std::string> commands = {
        "source.cd",       "source.radio",    "source.usb",       "precedent",       "lecture",
        "suivant",         "arret",           "ejecter",          "marche",          "bluetooth",
        "egaliseur",       "muet",            "volume",           "volume.pas",      "aleatoire",
        "repetition",      "liste.choisir",   "liste.defiler",    "memoire",         "recherche",
        "pays",            "genre",           "dossier",          "parcourir",       "station.pas",
        "fenetre.choisir", "fenetre.defiler", "fenetre.valider",  "fenetre.fermer",  "fenetre.saisie",
        "fenetre.effacer", "style.choisir",
        "egaliseur.bande", "egaliseur.plat",  "egaliseur.actif",  "egaliseur.styles", "egaliseur.style",
        "egaliseur.lire",  "egaliseur.enregistrer", "configuration",
    };
    return commands;
}

const FieldSpec* findField(const std::string& name) {
    for (const FieldSpec& field : fieldCatalog()) {
        if (name == field.name) {
            return &field;
        }
    }
    return nullptr;
}

bool isKnownCommand(const std::string& name) {
    const auto& commands = commandCatalog();
    return std::find(commands.begin(), commands.end(), name) != commands.end();
}

std::string formatClock(double seconds) {
    if (seconds < 0) {
        return {};
    }
    const int total = static_cast<int>(seconds);
    const int rest = total % 60;
    return std::to_string(total / 60) + (rest < 10 ? ":0" : ":") + std::to_string(rest);
}

} // namespace cdpstyle
