// Moteur de style : chargement, contrôle, textes, contacts et rendu du style Champagne comparé aux
// aperçus des maquettes. Avec un dossier en argument, y écrit les images rendues
#include "style/moteur/dot_font.h"
#include "../style/moteur/view.h"
#include "style/moteur/carrousel.h"
#include "test_check.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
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

// CD et USB ont leur bouton Stop, la radio un seul bouton Lecture/Arrêt (pas de Stop à part),
// et le bouton de marche n'est bleu qu'allumé
void testPowerAndStop(const Style& style) {
    for (const char* source : {"cd", "radio", "usb"}) {
        for (const auto& [w, h] : {std::make_pair(1440, 700), std::make_pair(412, 915)}) {
            View view(style);
            view.resize(w, h);
            Canvas canvas;
            canvas.resize(w, h);
            ScreenState s = demo();
            s.set("source", source);
            s.commands["marche"] = {true, true, false};
            view.render(canvas, s);
            const auto lit = canvas.image().rgba;
            bool play = false, stop = false;
            for (int y = 4; y < h; y += 8) {
                for (int x = 4; x < w; x += 8) {
                    for (const Command& c : view.press(static_cast<float>(x), static_cast<float>(y))) {
                        play = play || c.name == "lecture";
                        stop = stop || c.name == "arret";
                    }
                    view.release(-1, -1);
                }
            }
            CHECK(play);
            CHECK(stop == (std::string(source) != "radio"));
            s.commands["marche"].active = false;
            view.render(canvas, s);
            CHECK(canvas.image().rgba != lit);
        }
    }
}

// Spectre : bleu en bas, orange puis rouge dans les hautes valeurs
void testSpectrumColors(const Style& style) {
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    const auto count = [&](int level, int r, int g, int b) {
        ScreenState s = demo();
        s.spectrum.assign(36, level);
        view.render(canvas, s);
        const auto& pixels = canvas.image().rgba;
        size_t found = 0;
        for (size_t i = 0; i < pixels.size(); i += 4) {
            found += pixels[i] == r && pixels[i + 1] == g && pixels[i + 2] == b;
        }
        return found;
    };
    CHECK(count(50, 0xff, 0x9a, 0x2e) == 0 && count(50, 0xf0, 0x40, 0x2e) == 0);
    CHECK(count(75, 0xff, 0x9a, 0x2e) > 1000 && count(75, 0xf0, 0x40, 0x2e) == 0);
    CHECK(count(100, 0xff, 0x9a, 0x2e) > 1000 && count(100, 0xf0, 0x40, 0x2e) > 1000);
}

// Mémoires en grille : logo, appui long transmis à l'appareil, pages
void testMemories(const Style& style, const char* output) {
    for (const auto& [w, h] : {std::make_pair(1440, 700), std::make_pair(412, 915)}) {
        View view(style);
        view.resize(w, h);
        Canvas canvas;
        canvas.resize(w, h);
        ScreenState s = demo();
        s.set("source", "radio");
        s.commands["memoire"] = {true, false, false};
        s.memories.clear();
        const auto logo = std::make_shared<const std::vector<uint8_t>>(std::vector<uint8_t>{
            220, 30, 40, 255, 30, 40, 220, 255, 30, 40, 220, 255, 220, 30, 40, 255});
        for (int i = 1; i <= 64; ++i) {
            ListItem item{std::to_string(i), "", "", false, false};
            if (i <= 3) {
                item = {std::to_string(i), "Radio " + std::to_string(i), "", i == 1, true};
                if (i < 3) {
                    item.picture.rgba = logo;
                    item.picture.width = item.picture.height = 2;
                }
            }
            s.memories.push_back(item);
        }
        // Les mémoires atteintes par un contact, et les flèches de page
        const auto scan = [&](std::set<int>& slots, std::vector<std::pair<int, int>>& arrows) {
            view.render(canvas, s);
            for (int y = 4; y < h; y += 8) {
                for (int x = 4; x < w; x += 8) {
                    const auto down = view.press(static_cast<float>(x), static_cast<float>(y));
                    if (down.size() == 1 && down[0].name == "memoire") {
                        CHECK(down[0].phase == Phase::Press);
                        slots.insert(down[0].value);
                    } else if (down.empty()) {
                        arrows.emplace_back(x, y);
                    }
                    view.release(-1, -1);
                }
            }
        };
        std::set<int> first, second;
        std::vector<std::pair<int, int>> others, unused;
        scan(first, others);
        CHECK(first.size() == 16 && *first.begin() == 1 && *first.rbegin() == 16);
        if (output) {
            stbi_write_png((std::string(output) + "/memoires-" + std::to_string(w) + ".png").c_str(), w, h, 4,
                           canvas.image().rgba.data(), w * 4);
        }
        // La flèche de droite est le point le plus à droite qui change de page
        std::sort(others.begin(), others.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& [x, y] : others) {
            view.render(canvas, s);
            const auto before = canvas.image().rgba;
            view.press(static_cast<float>(x), static_cast<float>(y));
            CHECK(view.release(static_cast<float>(x), static_cast<float>(y)).empty());
            view.render(canvas, s);
            if (canvas.image().rgba != before) {
                break;
            }
        }
        scan(second, unused);
        CHECK(second.size() == 16 && *second.begin() == 17 && *second.rbegin() == 32);
    }
}

// Albums à pochettes : l'album central, ses voisins, les flèches et la fermeture
void testCovers(const Style& style, const char* output) {
    for (const auto& [w, h] : {std::make_pair(1440, 700), std::make_pair(412, 915)}) {
        View view(style);
        view.resize(w, h);
        Canvas canvas;
        canvas.resize(w, h);
        ScreenState s = demo();
        s.set("source", "usb");
        s.window.kind = WindowKind::Covers;
        s.window.lines = {"3 / 40"};
        s.window.selected = 2;
        const auto art = std::make_shared<const std::vector<uint8_t>>(std::vector<uint8_t>{
            220, 30, 40, 255, 30, 40, 220, 255, 30, 40, 220, 255, 220, 30, 40, 255});
        for (int i = 0; i < 5; ++i) {
            ListItem item{"", "Album " + std::to_string(i + 1), "Artiste", i == 2, true};
            if (i != 3) {
                item.picture.rgba = art;
                item.picture.width = item.picture.height = 2;
            }
            s.window.items.push_back(item);
        }
        view.render(canvas, s);
        std::set<std::string> seen;
        for (int y = 4; y < h; y += 8) {
            for (int x = 4; x < w; x += 8) {
                view.press(static_cast<float>(x), static_cast<float>(y));
                for (const Command& c : view.release(static_cast<float>(x), static_cast<float>(y))) {
                    seen.insert(c.name + ":" + std::to_string(c.value));
                }
            }
        }
        CHECK(seen.count("fenetre.choisir:2") && seen.count("fenetre.choisir:1") && seen.count("fenetre.choisir:3"));
        CHECK(seen.count("fenetre.defiler:-1") && seen.count("fenetre.defiler:1") && seen.count("fenetre.fermer:0"));
        if (output) {
            stbi_write_png((std::string(output) + "/albums-" + std::to_string(w) + ".png").c_str(), w, h, 4,
                           canvas.image().rgba.data(), w * 4);
        }
    }
}

// Appareil éteint : afficheur noir et voyants éteints, sauf le choix de la source
void testPowerOff(const Style& style, const char* output) {
    for (const auto& [w, h] : {std::make_pair(1440, 700), std::make_pair(412, 915)}) {
        View view(style);
        view.resize(w, h);
        Canvas canvas;
        canvas.resize(w, h);
        ScreenState s = demo();
        s.set("marche", false);
        view.render(canvas, s);
        const auto pixels = canvas.image().rgba;
        const auto count = [&](int r, int g, int b) {
            size_t found = 0;
            for (size_t i = 0; i < pixels.size(); i += 4) {
                found += pixels[i] == r && pixels[i + 1] == g && pixels[i + 2] == b;
            }
            return found;
        };
        CHECK(count(0x9b, 0xb8, 0xff) == 0 && count(0xff, 0x9a, 0x2e) == 0);   // ni titres ni spectre
        CHECK(count(0x4f, 0x8c, 0xff) > 20);                                   // voyant de la source
        if (output) {
            stbi_write_png((std::string(output) + "/eteint-" + std::to_string(w) + ".png").c_str(), w, h, 4,
                           canvas.image().rgba.data(), w * 4);
        }
    }
}

// Police à points : accents composés, ponctuation remplacée, écriture inconnue refusée
void testDotFont() {
    std::vector<DotGlyph> glyphs;
    CHECK(dotText("Aé ç’…", glyphs) && glyphs.size() == 8);
    CHECK(glyphs[0][0] == 0 && glyphs[1][kDotBody] != 0 && glyphs[3][kDotRows - 1] != 0);
    CHECK(!dotText("\xE4\xB8\xAD", glyphs));
}

// La liste des plages remplit la colonne : bien plus de quatre lignes sur un grand écran
void testTrackList(const Style& style) {
    View view(style);
    view.resize(1920, 1200);
    Canvas canvas;
    canvas.resize(1920, 1200);
    ScreenState s = demo();
    s.commands["liste.choisir"] = {true, false, false};
    s.list.clear();
    for (int i = 1; i <= 30; ++i) {
        s.list.push_back({std::to_string(i), "Plage", "3:00", i == 1, true});
    }
    view.render(canvas, s);
    std::set<int> rows;
    int lowest = 0;
    for (int y = 4; y < 1200; y += 8) {
        view.press(1500, static_cast<float>(y));
        for (const Command& c : view.release(1500, static_cast<float>(y))) {
            if (c.name == "liste.choisir") {
                rows.insert(c.value);
                lowest = y;
            }
        }
    }
    CHECK(rows.size() >= 9 && lowest > 800);
}

// En portrait, la liste montre la plage en cours et les suivantes
void testPortraitList(const Style& style) {
    View view(style);
    view.resize(540, 1200);
    Canvas canvas;
    canvas.resize(540, 1200);
    ScreenState s = demo();
    s.commands["liste.choisir"] = {true, false, false};
    s.list.clear();
    for (int i = 1; i <= 30; ++i) {
        s.list.push_back({std::to_string(i), "Plage", "3:00", i == 6, true});
    }
    view.render(canvas, s);
    std::set<int> rows;
    for (int y = 2; y < 1200; y += 4) {
        view.press(270, static_cast<float>(y));
        for (const Command& c : view.release(270, static_cast<float>(y))) {
            if (c.name == "liste.choisir") {
                rows.insert(c.value);
            }
        }
    }
    CHECK(rows.size() >= 4 && rows.count(5) == 1 && *rows.begin() == 5);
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

// Style B : se charge, se dessine dans les deux sens ; aiguilles et bouton de volume répondent
void testAnthracite(const char* out) {
    Style style;
    std::vector<std::string> errors;
    const bool loaded = loadStyle(kRoot + "/styles/anthracite", style, errors);
    for (const std::string& error : errors) {
        std::cerr << error << '\n';
    }
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    const struct { const char* name; int w, h; } screens[] = {
        {"paysage", 1440, 700}, {"portrait", 824, 1830}, {"large", 1920, 1200}};
    for (const auto& screen : screens) {
        View view(style);
        view.resize(screen.w, screen.h);
        Canvas quiet, loud;
        quiet.resize(screen.w, screen.h);
        loud.resize(screen.w, screen.h);
        ScreenState state = demoRadio();
        for (int n = static_cast<int>(state.memories.size()) + 1; n <= 64; ++n) {     // toutes les mémoires
            state.memories.push_back({std::to_string(n), "Station " + std::to_string(n), "", false, n < 20});
        }
        state.set("niveau_g", -40.0);
        state.set("niveau_d", -40.0);
        view.render(quiet, state);
        state.set("niveau_g", -6.0);
        state.set("niveau_d", -12.0);
        view.render(loud, state);
        CHECK(quiet.image().rgba != loud.image().rgba);      // les aiguilles ont bougé
        if (out) {
            stbi_write_png((std::string(out) + "/anthracite-" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           loud.image().rgba.data(), screen.w * 4);
            Canvas disc;
            disc.resize(screen.w, screen.h);
            ScreenState album = demo();
            for (int n = static_cast<int>(album.list.size()) + 1; n <= 17; ++n) {
                album.list.push_back({std::to_string(n), "Titre " + std::to_string(n), "", false, true});
            }
            view.render(disc, album);
            stbi_write_png((std::string(out) + "/anthracite-cd-" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           disc.image().rgba.data(), screen.w * 4);
        }
    }
}

// Style C : se charge, se dessine dans les deux sens ; crêtes-mètres, forme d'onde et teinte suivent l'état
void testGalerie(const char* out) {
    Style style;
    std::vector<std::string> errors;
    const bool loaded = loadStyle(kRoot + "/styles/galerie", style, errors);
    for (const std::string& error : errors) {
        std::cerr << error << '\n';
    }
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    const struct { const char* name; int w, h; } screens[] = {
        {"paysage", 1440, 700}, {"portrait", 824, 1830}, {"large", 1920, 1200}};
    for (const auto& screen : screens) {
        View view(style);
        view.resize(screen.w, screen.h);
        Canvas canvas;
        canvas.resize(screen.w, screen.h);
        ScreenState state = demo();
        for (int n = static_cast<int>(state.list.size()) + 1; n <= 17; ++n) {
            state.list.push_back({std::to_string(n), "Titre " + std::to_string(n), "", false, true});
        }
        const auto shot = [&] {
            view.render(canvas, state);
            return canvas.image().rgba;
        };
        state.set("niveau_g", -30.0);
        state.set("progression", 0.1);
        const auto before = shot();
        state.set("niveau_g", -6.0);
        CHECK(before != shot());                               // crête-mètre
        const auto quiet = shot();
        state.set("progression", 0.8);
        CHECK(quiet != shot());                                // forme d'onde
        const auto plain = canvas.image().rgba;
        const Picture kept = state.cover;
        state.cover = {};
        state.cover.width = state.cover.height = 8;
        state.cover.rgba = std::make_shared<std::vector<uint8_t>>(8 * 8 * 4, uint8_t{200});
        view.render(canvas, state);
        CHECK(std::memcmp(plain.data(), canvas.image().rgba.data(), 4) != 0);    // coin teinté
        state.cover = kept;
        if (out) {
            view.render(canvas, state);
            stbi_write_png((std::string(out) + "/galerie-" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           canvas.image().rgba.data(), screen.w * 4);
        }
    }
}

// Carrousel des albums : toucher choisit, glisser fait défiler, « fermer » est dans le bandeau
void testCarousel() {
    const CarouselLayout l = CarouselLayout::forScreen(1920, 1200);
    Window window;
    window.kind = WindowKind::Covers;
    window.items.resize(9);
    window.selected = 4;
    CarouselTouch touch;
    const auto tap = [&](float x, float y) {
        touch.press(x, y);
        return touch.release(l, window, x, y);
    };
    auto sent = tap(960, l.centerY);
    CHECK(sent.size() == 1 && sent[0].name == "fenetre.choisir" && sent[0].value == 4);
    sent = tap(960 + l.x(2), l.centerY);
    CHECK(sent.size() == 1 && sent[0].value == 6);
    sent = tap(1900, 1180);
    CHECK(sent.size() == 1 && sent[0].name == "fenetre.fermer");
    CHECK(tap(960, 20).empty());
    touch.press(1200, l.centerY);
    sent = touch.move(l, 1200 - l.unit * 0.75f, l.centerY);
    CHECK(sent.size() == 1 && sent[0].name == "fenetre.defiler" && sent[0].value == 2);
    CHECK(touch.release(l, window, 700, l.centerY).empty());     // un glissement ne choisit rien
}

// Styles D et suivants : se chargent et se dessinent dans les deux sens ; le volume, et les crêtes-mètres
// s'il y en a, suivent l'état
void testStyle(const char* out, const std::string& id, bool meters) {
    Style style;
    std::vector<std::string> errors;
    const bool loaded = loadStyle(kRoot + "/styles/" + id, style, errors);
    for (const std::string& error : errors) {
        std::cerr << error << '\n';
    }
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    const struct { const char* name; int w, h; } screens[] = {
        {"paysage", 1440, 700}, {"portrait", 824, 1830}, {"large", 1920, 1200}};
    for (const auto& screen : screens) {
        View view(style);
        view.resize(screen.w, screen.h);
        Canvas canvas;
        canvas.resize(screen.w, screen.h);
        ScreenState state = demo();
        for (int n = static_cast<int>(state.list.size()) + 1; n <= 17; ++n) {
            state.list.push_back({std::to_string(n), "Titre " + std::to_string(n), "", false, true});
        }
        state.set("niveau_g", -6);
        state.set("niveau_d", -12);
        state.set("volume", 60);
        const auto shot = [&] {
            view.render(canvas, state);
            return canvas.image().rgba;
        };
        const auto first = shot();
        if (out) {
            stbi_write_png((std::string(out) + "/" + id + "-" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           canvas.image().rgba.data(), screen.w * 4);
        }
        state.dial = {"Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot"};
        state.set("niveau_g", -30);
        const auto quieter = shot();
        CHECK((quieter != first) == meters);
        state.set("volume", 20);
        CHECK(shot() != quieter);
    }
}

// La police réduite du style japonais a chacun de ses caractères
void testKanji() {
    Style style;
    std::vector<std::string> errors;
    CHECK(loadStyle(kRoot + "/styles/japonais", style, errors));
    const auto found = style.fonts.find("kj");
    CHECK(found != style.fonts.end());
    if (found == style.fonts.end()) {
        return;
    }
    for (const char* sign : {"\xE7\x9B\xA4", "\xE6\x94\xBE", "\xE9\x80\x81", "\xE9\x9F\xB3", "\xE6\xBA\x90", "\xE3\x82\x92", "\xE8\x81\xB4", "\xE3\x81\x8F", "\xE9\x87\x8F"}) {
        CHECK(found->second->has(sign));
    }
}

} // namespace

// Les ronds dans l'eau sont tracés par-dessus : après plusieurs images animées, l'écran est
// exactement celui d'un dessin complet au même instant
void testRipples() {
    Style style;
    std::vector<std::string> errors;
    CHECK(loadStyle(kRoot + "/styles/zen", style, errors));
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    ScreenState state = demo();
    state.set("etat", "lecture");
    view.update(canvas, state);
    CHECK(view.animating());
    for (int i = 1; i <= 5; ++i) {
        view.setTime(i * 0.4);
        CHECK(!view.update(canvas, state).empty());
    }
    Canvas whole;
    whole.resize(1440, 700);
    view.render(whole, state);
    CHECK(canvas.image().rgba == whole.image().rgba);
    state.set("etat", "arret");
    view.update(canvas, state);
    CHECK(!view.animating());
}

// Le fond vide se distingue des touches
void testBackground() {
    Style style;
    std::vector<std::string> errors;
    CHECK(loadStyle(kRoot + "/styles/champagne", style, errors));
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    view.render(canvas, demo());
    CHECK(!view.touches(3, 3));
    CHECK(view.touches(1380, 55));     // la touche marche
}

// Appui : visible même si le doigt est parti avant le dessin, puis effacé après 150 ms
void testPressMark(const Style& style, const char* out) {
    View view(style);
    view.resize(1440, 700);
    Canvas canvas;
    canvas.resize(1440, 700);
    const ScreenState state = demo();
    const auto shot = [&](double time, const char* name) {
        view.setTime(time);
        view.render(canvas, state);
        if (out && name) {
            stbi_write_png((std::string(out) + "/appui-" + name + ".png").c_str(), 1440, 700, 4,
                           canvas.image().rgba.data(), 1440 * 4);
        }
        return canvas.image().rgba;
    };
    const auto rest = shot(1.0, "repos");
    CHECK(!view.press(300, 55).empty());
    view.release(300, 55);
    CHECK(shot(2.0, "appuye") != rest);
    CHECK(view.animating());
    CHECK(shot(2.3, nullptr) == rest);
    view.press(300, 55);
    view.release(5, 5);                 // relâché ailleurs : rien ne reste
    CHECK(shot(3.0, nullptr) == rest);
}

// Sans analyseur de spectre : ses niveaux ne changent plus rien à l'écran, et la pochette passe en
// fond de l'afficheur dans les six styles qui l'avaient
void testBackdrop(const char* out) {
    auto pixels = std::make_shared<std::vector<uint8_t>>();
    constexpr int kSide = 300;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const bool disc = (x - 190) * (x - 190) + (y - 110) * (y - 110) < 70 * 70;
            pixels->insert(pixels->end(), {static_cast<uint8_t>(disc ? 250 : x * 220 / kSide),
                                           static_cast<uint8_t>(disc ? 210 : 40 + y * 120 / kSide),
                                           static_cast<uint8_t>(disc ? 120 : 200 - y * 150 / kSide), 255});
        }
    }
    for (const std::string id : {"champagne", "futuriste", "annees-50", "japonais", "scandinave", "zen"}) {
        Style style;
        std::vector<std::string> errors;
        CHECK(loadStyle(kRoot + "/styles/" + id, style, errors));
        const struct { const char* name; int w, h; } screens[] = {{"paysage", 1440, 700}, {"portrait", 824, 1830}};
        for (const auto& screen : screens) {
            View view(style);
            view.resize(screen.w, screen.h);
            view.setSpectrum(false);
            Canvas canvas;
            canvas.resize(screen.w, screen.h);
            ScreenState state = demo();
            const auto shot = [&] {
                view.render(canvas, state);
                return canvas.image().rgba;
            };
            const auto bare = shot();
            state.spectrum.assign(state.spectrum.size(), 100);
            CHECK(shot() == bare);
            state.cover.width = state.cover.height = kSide;
            state.cover.rgba = pixels;
            CHECK(shot() != bare);
            if (out) {
                stbi_write_png((std::string(out) + "/fond-" + id + "-" + screen.name + ".png").c_str(), screen.w,
                               screen.h, 4, canvas.image().rgba.data(), screen.w * 4);
            }
        }
    }
}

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
    testAnthracite(argc > 1 ? argv[1] : nullptr);
    testGalerie(argc > 1 ? argv[1] : nullptr);
    testStyle(argc > 1 ? argv[1] : nullptr, "scandinave", true);
    testStyle(argc > 1 ? argv[1] : nullptr, "japonais", false);
    testStyle(argc > 1 ? argv[1] : nullptr, "rustique", true);
    testStyle(argc > 1 ? argv[1] : nullptr, "art-deco", true);
    testStyle(argc > 1 ? argv[1] : nullptr, "futuriste", false);
    testStyle(argc > 1 ? argv[1] : nullptr, "annees-50", false);
    testStyle(argc > 1 ? argv[1] : nullptr, "zen", false);
    testBackdrop(argc > 1 ? argv[1] : nullptr);
    testRipples();
    testBackground();
    testKanji();
    testTexts(style);
    testTouch(style);
    testPressMark(style, argc > 1 ? argv[1] : nullptr);
    testUpdate(style);
    testBandDrag(style);
    testPowerAndStop(style);
    testSpectrumColors(style);
    testPowerOff(style, argc > 1 ? argv[1] : nullptr);
    testDotFont();
    testCarousel();
    testTrackList(style);
    testPortraitList(style);
    testCovers(style, argc > 1 ? argv[1] : nullptr);
    testMemories(style, argc > 1 ? argv[1] : nullptr);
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
            // Le spectre de l'aperçu est aléatoire ; les titres en points, demandés, s'écartent aussi de la
            // maquette, davantage en portrait où ils occupent plus de place. Le spectre a aussi moins de barres et
            // de briques que la maquette, pour le Raspberry Pi Zero W
            CHECK(mean >= 0 && mean < (screen.w < screen.h ? 27 : 17));    // listes agrandies à la demande
        }
        if (argc > 1) {
            stbi_write_png((std::string(argv[1]) + "/" + screen.name + ".png").c_str(), screen.w, screen.h, 4,
                           canvas.image().rgba.data(), screen.w * 4);
        }
    }
    return TEST_RESULT();
}
