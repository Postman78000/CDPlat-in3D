#pragma once

// Contrat entre les appareils et les styles (docs/Conception — Contrat et paquets de style).
// Les styles ne connaissent que ce fichier ; aucune règle d'appareil ni aucun dessin ici.

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace cdpstyle {

inline constexpr int kContractVersion = 1;

enum class FieldType { Text, Number, Flag };

struct FieldSpec {
    const char* name;
    FieldType type;
};

// Champs et commandes connus : le chargement d'un style refuse les autres
const std::vector<FieldSpec>& fieldCatalog();
const std::vector<std::string>& commandCatalog();
const FieldSpec* findField(const std::string& name);
bool isKnownCommand(const std::string& name);

using Value = std::variant<std::string, double, bool>;

// Pochette ou logo : image encodée (PNG, JPEG) ou pixels RGBA. Vide : rien à montrer
struct Picture {
    std::shared_ptr<const std::string> encoded;
    std::shared_ptr<const std::vector<uint8_t>> rgba;
    int width{0};
    int height{0};
    std::string origin;     // « base », « dossier », « station »

    bool empty() const { return !encoded && !rgba; }
};

// Ligne de la liste (plages, file de lecture, fenêtre) ou mémoire radio
struct ListItem {
    std::string number;
    std::string text;
    std::string detail;
    bool current{false};
    bool filled{true};      // mémoire libre : false
    Picture picture{};      // logo de la station mémorisée
};

struct CommandState {
    bool available{false};
    bool active{false};
    bool blinking{false};
};

// Covers : albums à pochettes ; `selected` est l'album central, les autres l'encadrent
enum class WindowKind { None, List, TextInput, Keypad, Message, Equalizer, Covers };

struct Window {
    WindowKind kind{WindowKind::None};
    std::string title;
    std::vector<std::string> lines;
    std::vector<ListItem> items;
    int selected{-1};
    int position{0};        // Covers : rang de l'album central parmi tous les albums
    std::string input;      // texte ou code saisi
    bool loading{false};
    bool confirm{false};    // la fenêtre attend « valider » ou « fermer »
    bool symbols{false};    // TextInput : clavier en minuscules avec une rangée « . @ - _ » (adresse e-mail)
    int page{0};            // TextInput : clavier complet (clé Wi-Fi), 1 minuscules, 2 majuscules, 3 symboles
    int eye{0};             // TextInput : touche de la saisie masquée, 1 œil fermé, 2 ouvert ; 0 : aucune
    // Égaliseur : un curseur par bande (items : leurs fréquences), en dixièmes de dB
    std::vector<int> levels;
    int range{0};           // étendue : de -range à +range
    bool enabled{true};
    std::vector<std::string> choices;   // styles de musique, quand leur liste est ouverte
};

struct ScreenState {
    std::map<std::string, Value> fields;
    std::map<std::string, CommandState> commands;
    std::vector<ListItem> list;
    std::vector<ListItem> memories;
    std::vector<int> spectrum;      // niveaux de 0 à 100
    std::vector<std::string> dial;  // radio : stations réparties sur la graduation du cadran
    Picture cover;
    Window window;

    // Un texte vide n'est pas un champ : rien n'est inventé ni affiché
    void set(const std::string& name, const std::string& value) {
        if (!value.empty()) {
            fields[name] = value;
        }
    }
    void set(const std::string& name, const char* value) { set(name, std::string(value)); }
    void set(const std::string& name, double value) { fields[name] = value; }
    void set(const std::string& name, int value) { fields[name] = static_cast<double>(value); }
    void set(const std::string& name, bool value) { fields[name] = value; }

    bool has(const std::string& name) const { return fields.count(name) != 0; }
    std::string text(const std::string& name) const { return get<std::string>(name); }
    double number(const std::string& name) const { return get<double>(name); }
    bool flag(const std::string& name) const { return get<bool>(name); }
    CommandState command(const std::string& name) const {
        const auto it = commands.find(name);
        return it == commands.end() ? CommandState{} : it->second;
    }

private:
    template <class T>
    T get(const std::string& name) const {
        const auto it = fields.find(name);
        if (it == fields.end() || !std::holds_alternative<T>(it->second)) {
            return T{};
        }
        return std::get<T>(it->second);
    }
};

// Press et Release suivent le doigt (l'appui long reste décidé par l'appareil) ; Tap fait les deux
enum class Phase { Press, Release, Cancel, Tap };

struct Command {
    std::string name;
    Phase phase{Phase::Tap};
    int value{0};           // volume, crans, ligne choisie, numéro de mémoire
    std::string text{};     // saisie
};

// « 4:05 » ; chaîne vide si la durée est inconnue (négative)
std::string formatClock(double seconds);

} // namespace cdpstyle
