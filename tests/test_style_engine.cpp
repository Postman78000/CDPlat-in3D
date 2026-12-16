// Moteur de style : chargement, contrôle, textes, contacts et rendu du style Champagne comparé aux
// aperçus des maquettes. Avec un dossier en argument, y écrit les images rendues
#include "../style/moteur/view.h"
#include "test_check.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>

using namespace cdpstyle;
namespace fs = std::filesystem;

namespace {

const std::string kRoot = CDP_TEST_ROOT;

// Les données de démonstration de la maquette, en CD
ScreenState demo() {
    ScreenState s;
    s.set("source", "cd");
    s.set("marche", true);
    s.set("numero", 1);
    s.set("total", 17);
    s.set("format", "CD-DA 16/44.1");
    s.set("principal", "Bee Gees");
    s.set("titre", "Stayin' Alive");
    s.set("album", "Saturday Night Fever");
    s.set("annee", "1977");
    s.set("temps", "1:16");
    s.set("reste", "-3:29");
    s.set("progression", 0.27);
    s.set("duree_totale", "75:52");
    s.set("volume", 42);
    s.list = {{"01", "Stayin' Alive", "4:45", true, true},
              {"02", "How Deep Is Your Love", "4:05", false, true},
              {"03", "Night Fever", "3:33", false, true},
              {"04", "More Than a Woman", "3:17", false, true}};
    for (int i = 0; i < 36; ++i) {
        s.spectrum.push_back(20 + (i * 53) % 80);
    }
    return s;
}

ScreenState demoRadio() {
    ScreenState s = demo();
    s.fields.clear();
    s.set("source", "radio");
    s.set("marche", true);
    s.set("surtitre", "P1");
    s.set("format", "AAC+ 128k");
    s.set("principal", "Jazz Lounge");
    s.set("titre", "Miles Davis — So What");
    s.set("album", "Kind of Blue");
    s.set("annee", "1959");
    s.set("direct", true);
    s.set("tampon", 80);
    s.set("volume", 42);
    s.memories = {{"1", "Jazz Lounge", "JAZZ", true, true}, {"2", "Classique 24", "CLASS.", false, true},
                  {"3", "Infos Live", "INFO", false, true}, {"4", "", "", false, false}};
    return s;
}

ScreenState demoUsb() {
    ScreenState s = demo();
    s.set("source", "usb");
    s.set("numero", 8);
    s.set("total", 13);
    s.set("format", "FLAC 24/96");
    s.set("principal", "Daft Punk");
    s.set("titre", "Get Lucky");
    s.set("album", "Random Access Memories");
    s.set("annee", "2013");
    s.set("liste.info", "/Musique/Daft Punk");
    s.list = {{"08", "Get Lucky", "6:09", true, true}, {"09", "Beyond", "4:50", false, true},
              {"10", "Motherboard", "5:41", false, true}, {"11", "Fragments of Time", "4:39", false, true}};
    return s;
}

// Écart moyen par canal avec l'aperçu de la maquette, de 0 à 255 ; -1 : aperçu illisible  (l'aperçu portrait est à l'échelle 2)
double difference(const Canvas& canvas, const std::string& preview) {
    std::ifstream in(fs::u8path(kRoot + "/docs/maquettes/interface-unifiee/apercus/" + preview),
                     std::ios::binary);
    const std::string data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(data.data()),
                                                  static_cast<int>(data.size()), &w, &h, &channels, 4);
    if (!pixels || w != canvas.width() || h != canvas.height()) {
        stbi_image_free(pixels);
        return -1;
    }
    double total = 0;
    for (int i = 0; i < w * h; ++i) {
        for (int c = 0; c < 3; ++c) {
            total += std::abs(static_cast<int>(pixels[i * 4 + c]) - static_cast<int>(canvas.image().rgba[i * 4 + c]));
        }
    }
    stbi_image_free(pixels);
    return total / (3.0 * w * h);
}

void testTexts(const Style& style) {
    const View view(style);
    ScreenState s = demo();
    CHECK(view.format("@entete_cd", s) == "CD · PLAGE 01/17");
    CHECK(view.format("@album", s) == "Saturday Night Fever · 1977");
    s.fields.erase("annee");
    CHECK(view.format("@album", s) == "Saturday Night Fever");
    CHECK(view.format("{genre}", s).empty());
    CHECK(View(style, "en").format("@entete_cd", s) == "CD · TRACK 01/17");
}

void testTouch(const Style& style) {
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    ScreenState s = demo();
    view.render(canvas, s);
    auto commands = view.press(300, 55);                  // touche CD
    CHECK(commands.size() == 1 && commands[0].name == "source.cd" && commands[0].phase == Phase::Press);
    commands = view.release(300, 55);
    CHECK(commands.size() == 1 && commands[0].phase == Phase::Release);
    view.press(300, 55);
    commands = view.release(5, 5);                        // relâché ailleurs
    CHECK(commands.size() == 1 && commands[0].phase == Phase::Cancel);
    commands = view.press(1100, 222);                     // deuxième plage de la liste
    CHECK(commands.size() == 1 && commands[0].name == "liste.choisir" && commands[0].value == 1);
    view.release(1100, 222);
    commands = view.press(488, 643);                      // milieu du curseur
    CHECK(commands.size() == 1 && commands[0].name == "volume" && commands[0].value > 45 && commands[0].value < 55);
    commands = view.move(2000, 643);
    CHECK(commands.size() == 1 && commands[0].value == 100);
    view.release(2000, 643);
    CHECK(view.press(5, 300).empty());
}

ScreenState withWindow(WindowKind kind) {
    ScreenState s = demo();
    s.window.kind = kind;
    if (kind == WindowKind::List) {
        s.window.title = "PAYS";
        for (const char* name : {"Allemagne", "Belgique", "Canada", "Espagne", "France", "Italie", "Japon", "Suisse"}) {
            s.window.items.push_back({"", name, "120", false, true});
        }
        s.window.selected = 4;
    } else if (kind == WindowKind::TextInput) {
        s.set("source", "radio");
        s.window.input = "JAZ";
        s.window.lines = {"Jazz Lounge"};
    } else if (kind == WindowKind::Equalizer) {
        s.window.title = "ÉGALISEUR · LECTEUR DE CD";
        s.window.lines = {"1k Hz   +3,0 dB"};
        s.window.range = 120;
        s.window.selected = 17;
        const char* names[] = {"20", "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315",
                               "400", "500", "630", "800", "1k", "1,25k", "1,6k", "2k", "2,5k", "3,15k", "4k",
                               "5k", "6,3k", "8k", "10k", "12,5k", "16k", "20k"};
        for (int i = 0; i < 31; ++i) {
            s.window.items.push_back({"", names[i], "", false, true});
            s.window.levels.push_back((i % 9 - 4) * 25);
        }
    } else if (kind == WindowKind::Keypad) {
        s.window.input = "12";
    } else {
        s.window.title = "ERREUR";
        s.window.lines = {"Le format de ce fichier n'est pas pris en charge par le lecteur."};
        s.window.confirm = true;
    }
    return s;
}

// Balaie l'écran et relève les commandes que la fenêtre peut envoyer
std::set<std::string> reachable(View& view, int width, int height) {
    std::set<std::string> found;
    for (int y = 4; y < height; y += 8) {
        for (int x = 4; x < width; x += 8) {
            const auto down = view.press(static_cast<float>(x), static_cast<float>(y));
            // Rien au contact : une seule commande, au relâchement. Les curseurs suivent le doigt
            CHECK(down.empty() || down.front().name == "egaliseur.bande");
            for (const Command& c : view.release(static_cast<float>(x), static_cast<float>(y))) {
                if (c.name == "egaliseur.bande") {
                    CHECK(c.phase == Phase::Release);
                    found.insert("bande:" + std::to_string(c.value));
                    continue;
                }
                CHECK(c.phase == Phase::Tap);
                found.insert(c.name + ":" + (c.text.empty() ? std::to_string(c.value) : c.text));
            }
        }
    }
    return found;
}

void testWindows(const Style& style, const char* output) {
    const struct { const char* name; WindowKind kind; std::vector<std::string> expected; } cases[] = {
        {"liste", WindowKind::List, {"fenetre.choisir:4", "fenetre.fermer:0"}},
        {"saisie", WindowKind::TextInput, {"fenetre.saisie:A", "fenetre.saisie: ", "fenetre.effacer:0",
                                            "fenetre.valider:0", "fenetre.defiler:1", "fenetre.fermer:0"}},
        {"code", WindowKind::Keypad, {"fenetre.saisie:0", "fenetre.saisie:9", "fenetre.effacer:0",
                                       "fenetre.valider:0"}},
        {"message", WindowKind::Message, {"fenetre.valider:0", "fenetre.fermer:0"}},
        {"egaliseur", WindowKind::Equalizer, {"bande:0", "bande:30", "egaliseur.plat:0", "egaliseur.actif:0",
                                              "egaliseur.styles:0", "egaliseur.lire:0", "egaliseur.enregistrer:0",
                                              "fenetre.fermer:0"}}};
    for (const auto& item : cases) {
        for (const auto& [w, h] : {std::make_pair(1440, 700), std::make_pair(412, 915)}) {
            View view(style);
            view.resize(w, h);
            Canvas canvas;
            canvas.resize(w, h);
            view.render(canvas, withWindow(item.kind));
            if (output) {
                const std::string file = std::string(output) + "/fenetre-" + item.name + "-" + std::to_string(w) + ".png";
                stbi_write_png(file.c_str(), w, h, 4, canvas.image().rgba.data(), w * 4);
            }
            const auto found = reachable(view, w, h);
            for (const std::string& command : item.expected) {
                CHECK(found.count(command));
            }
            // La façade derrière la fenêtre ne répond plus
            for (const std::string& command : found) {
                CHECK(command.rfind("fenetre.", 0) == 0 || command.rfind("egaliseur.", 0) == 0 ||
                      command.rfind("bande:", 0) == 0);
            }
        }
    }
}

// Le dessin par zones doit donner exactement l'image d'un dessin complet, pour chaque changement
void testUpdate(const Style& style) {
    View partial(style), full(style);
    Canvas canvas, reference;
    for (View* view : {&partial, &full}) {
        view->resize(1440, 700);
    }
    canvas.resize(1440, 700);
    reference.resize(1440, 700);
    ScreenState s = demo();
    CHECK(partial.update(canvas, s).size() == 1);
    CHECK(partial.update(canvas, s).empty());             // rien n'a changé : rien à dessiner
    const auto check = [&](const char* what, double maximum) {
        const auto before = std::chrono::steady_clock::now();
        const auto areas = partial.update(canvas, s);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        full.render(reference, s);
        CHECK(canvas.image().rgba == reference.image().rgba);
        double surface = 0;
        for (const IRect& a : areas) {
            surface += static_cast<double>(a.w) * a.h;
        }
        surface /= 1440.0 * 700;
        std::cout << what << " : " << areas.size() << " zone(s), " << surface * 100 << " % de l'écran, " << ms << " ms\n";
        CHECK(!areas.empty() && surface <= maximum);
    };
    for (int& level : s.spectrum) {
        level = 100 - level;
    }
    check("spectre", 0.12);
    s.set("temps", "1:17");
    s.set("reste", "-3:28");
    s.set("progression", 0.272);
    check("temps", 0.08);
    s.set("volume", 60);
    check("volume", 0.12);
    s.list[0].current = false;
    s.list[1].current = true;
    check("plage suivante", 0.2);
    s.window = withWindow(WindowKind::List).window;
    check("fenêtre ouverte", 1.0);
    s.window.selected = 5;
    check("autre ligne", 0.2);
    s.window = {};
    check("fenêtre fermée", 1.0);
}

// Le doigt posé sur une bande puis glissé : le niveau suit, borné, et passe d'une bande à l'autre
void testBandDrag(const Style& style) {
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    view.render(canvas, withWindow(WindowKind::Equalizer));
    float x = 150;
    std::vector<Command> down;
    for (; x < 700 && down.empty(); x += 2) {
        down = view.press(x, 300);
    }
    CHECK(!down.empty() && down.front().phase == Phase::Press);
    const auto top = view.move(x, -500);
    CHECK(!top.empty() && top.front().text == "120");
    const auto next = view.move(x + 100, 5000);
    CHECK(!next.empty() && next.front().text == "-120" && next.front().value > down.front().value);
    const auto up = view.release(x + 100, 5000);
    CHECK(up.size() == 1 && up.front().phase == Phase::Release);
}

void testErrors() {
    const fs::path folder = fs::temp_directory_path() / "cdp_style_essai";
    fs::create_directories(folder);
    std::ofstream(folder / "style.json") << R"({"id":"x","contrat":99})";
    Style broken;
    std::vector<std::string> errors;
    CHECK(!loadStyle(folder.u8string(), broken, errors) && !errors.empty());
    std::ofstream(folder / "style.json") << R"({"id":"x","contrat":1})";
    std::ofstream(folder / "paysage.json")
        << R"({"largeur":10,"hauteur":10,"racine":{"type":"rangee","commande":"inconnue","texte":"{rien}"}})";
    Style other;
    CHECK(!loadStyle(folder.u8string(), other, errors));
    CHECK(errors.size() >= 3);                            // commande, champ, portrait absent
    fs::remove_all(folder);
}

} // namespace

int main(int argc, char** argv) {
    Style style;
    std::vector<std::string> errors;
    const bool loaded = loadStyle(kRoot + "/styles/champagne", style, errors);
    for (const std::string& error : errors) {
        std::cerr << error << '\n';
    }
    CHECK(loaded);
    testErrors();
    if (!loaded) {
        return TEST_RESULT();
    }
    testTexts(style);
    testTouch(style);
    testUpdate(style);
    testBandDrag(style);
    testWindows(style, argc > 1 ? argv[1] : nullptr);
    if (argc > 1) {
        for (const auto& [name, state] : {std::make_pair("radio", demoRadio()), std::make_pair("usb", demoUsb())}) {
            View view(style);
            view.resize(1440, 700);
            Canvas canvas;
            canvas.resize(1440, 700);
            view.render(canvas, state);
            stbi_write_png((std::string(argv[1]) + "/" + name + ".png").c_str(), 1440, 700, 4,
                           canvas.image().rgba.data(), 1440 * 4);
        }
    }

    const struct { const char* name; int w, h; } screens[] = {
        {"paysage", 1440, 700}, {"portrait", 824, 1830}, {"large", 1920, 1200}, {"petit", 1024, 600}};
    for (const auto& screen : screens) {
        View view(style);
        view.resize(screen.w, screen.h);
        Canvas canvas;
        canvas.resize(screen.w, screen.h);
        view.render(canvas, demo());
        if (std::string(screen.name) == "paysage" || std::string(screen.name) == "portrait") {
            const double mean = difference(canvas, std::string("A-champagne-") + screen.name + ".png");
            std::cout << screen.name << " : écart moyen " << mean << '\n';
            CHECK(mean >= 0 && mean < 13);      // le spectre de l'aperçu est aléatoire
        }
        if (argc > 1) {
            stbi_write_png((std::string(argv[1]) + "/" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           canvas.image().rgba.data(), screen.w * 4);
        }
    }
    return TEST_RESULT();
}
