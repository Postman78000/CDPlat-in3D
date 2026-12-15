// Exporte les éléments 2D de l'interface 3D, pour l'interface 2D en framebuffer (Raspberry Pi).
//
// Outil de développement : il n'est ni livré ni installé. Il rend la façade du lecteur de CD avec le
// vrai moteur de rendu (SceneRenderer), hors écran, dans chaque état utile, puis enregistre :
//   - fond.png          la façade au repos, appareil éteint (afficheur éteint, touches éteintes) ;
//   - allume.png        ce qui change à la mise sous tension (afficheur allumé, touches actives) ;
//   - <touche>_<état>   chaque touche éteinte, allumée, enfoncée ou désactivée ;
//   - volume_NNN.png    la poignée du volume (curseur ou bouton rotatif) à plusieurs positions ;
//   - popup_*.png       le cadre des fenêtres Bluetooth, code PIN et télécommande ;
//   - description.json  rectangles (en pixels de l'image), états et fichiers de chaque élément.
// Chaque image est un rectangle recadré de l'image complète : la poser au bon endroit sur « fond »
// redonne le rendu 3D au pixel près (voir --verifier). L'image 4K est la référence ; les définitions
// plus petites en sont déduites par réduction (moyenne par surface), sauf 1024 x 600 et 1024 x 768,
// rendues directement à leur taille.
//
// Usage : export_2d --ui <dossier ui/> --sortie <dossier> [--finition champagne,argent,noir,acajou]
//                   [--rapport 16x9,4x3] [--definition 4k,2k5,fhd,petit] [--verifier] [--liste]
#include "../plugins/common/gles_core/finish.h"
#include "../plugins/common/gles_core/gl.h"
#include "../plugins/common/gles_core/gl_window.h"
#include "../plugins/common/gles_core/quality.h"
#include "../plugins/player_champagne_gles/core/animator.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "../plugins/player_champagne_gles/core/view_state.h"
#include "../plugins/player_champagne_gles/render/scene.h"
#include "../core/platform_paths.h"

#include <nlohmann/json.hpp>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace cdp3d;
using nlohmann::json;
namespace fs = std::filesystem;

namespace {

// ------------------------------------------------------------------ définitions d'écran

struct Definition {
    std::string name;   // « 4k »
    int width;
    int height;
    bool native;        // rendue directement à sa taille, sans réduction depuis la référence
};

struct Aspect {
    std::string name;   // « 16x9 »
    std::vector<Definition> definitions;
};

// Le 4K sert de référence ; 2,5K et Full HD en sont déduits. 1024 x 600 (petit écran 7 pouces) est
// rendu directement : sa proportion n'est pas exactement 16/9. En 4/3, 1024 x 768 joue ce rôle.
const std::vector<Aspect>& aspects() {
    static const std::vector<Aspect> all = {
        {"16x9", {{"4k", 3840, 2160, false}, {"2k5", 2560, 1440, false},
                  {"fhd", 1920, 1080, false}, {"petit", 1024, 600, true}}},
        {"4x3", {{"4k", 2880, 2160, false}, {"2k5", 1920, 1440, false},
                 {"fhd", 1440, 1080, false}, {"petit", 1024, 768, true}}},
    };
    return all;
}

// ------------------------------------------------------------------ images

struct IRect {
    int x{0}, y{0}, w{0}, h{0};
    bool empty() const { return w <= 0 || h <= 0; }
};

json toJson(const IRect& r) { return json{{"x", r.x}, {"y", r.y}, {"w", r.w}, {"h", r.h}}; }

IRect unite(const IRect& a, const IRect& b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    const int x0 = std::min(a.x, b.x), y0 = std::min(a.y, b.y);
    const int x1 = std::max(a.x + a.w, b.x + b.w), y1 = std::max(a.y + a.h, b.y + b.h);
    return {x0, y0, x1 - x0, y1 - y0};
}

// Écart de bruit toléré entre deux rendus du même état (mesuré : 1 niveau sur 255)
constexpr int kNoise = 1;

// Rectangle englobant les pixels qui diffèrent (couleur seulement), dans `limit`
IRect differenceBox(const ImageData& a, const ImageData& b, const IRect& limit) {
    int minX = a.width, minY = a.height, maxX = -1, maxY = -1;
    const int x1 = std::min(a.width, limit.x + limit.w), y1 = std::min(a.height, limit.y + limit.h);
    for (int y = std::max(0, limit.y); y < y1; ++y) {
        const uint8_t* pa = a.at(0, y);
        const uint8_t* pb = b.at(0, y);
        for (int x = std::max(0, limit.x); x < x1; ++x) {
            // Le rendu du GPU varie d'un niveau d'une image à l'autre : on l'ignore
            if (std::abs(pa[x * 4] - pb[x * 4]) > kNoise || std::abs(pa[x * 4 + 1] - pb[x * 4 + 1]) > kNoise ||
                std::abs(pa[x * 4 + 2] - pb[x * 4 + 2]) > kNoise) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    return maxX < 0 ? IRect{} : IRect{minX, minY, maxX - minX + 1, maxY - minY + 1};
}

ImageData crop(const ImageData& source, const IRect& r) {
    ImageData out;
    out.resize(r.w, r.h);
    for (int y = 0; y < r.h; ++y) {
        std::copy(source.at(r.x, r.y + y), source.at(r.x, r.y + y) + r.w * 4, out.at(0, y));
    }
    return out;
}

void paste(ImageData& target, const ImageData& piece, int x, int y) {
    for (int row = 0; row < piece.height; ++row) {
        if (y + row < 0 || y + row >= target.height) {
            continue;
        }
        std::copy(piece.at(0, row), piece.at(0, row) + piece.width * 4, target.at(x, y + row));
    }
}

// Réduction par moyenne pondérée par la surface couverte (pas de repliement du motif)
ImageData scaleTo(const ImageData& source, int width, int height) {
    if (source.width == width && source.height == height) {
        return source;
    }
    const double sx = static_cast<double>(source.width) / width;
    const double sy = static_cast<double>(source.height) / height;
    std::vector<float> horizontal(static_cast<size_t>(width) * source.height * 3);
    for (int y = 0; y < source.height; ++y) {
        const uint8_t* row = source.at(0, y);
        for (int x = 0; x < width; ++x) {
            const double from = x * sx, to = (x + 1) * sx;
            double sum[3] = {0, 0, 0}, weight = 0;
            for (int i = static_cast<int>(from); i < std::min(source.width, static_cast<int>(std::ceil(to))); ++i) {
                const double w = std::min<double>(i + 1, to) - std::max<double>(i, from);
                for (int c = 0; c < 3; ++c) {
                    sum[c] += w * row[i * 4 + c];
                }
                weight += w;
            }
            for (int c = 0; c < 3; ++c) {
                horizontal[(static_cast<size_t>(y) * width + x) * 3 + c] = static_cast<float>(sum[c] / weight);
            }
        }
    }
    ImageData out;
    out.resize(width, height);
    for (int y = 0; y < height; ++y) {
        const double from = y * sy, to = (y + 1) * sy;
        for (int x = 0; x < width; ++x) {
            double sum[3] = {0, 0, 0}, weight = 0;
            for (int j = static_cast<int>(from); j < std::min(source.height, static_cast<int>(std::ceil(to))); ++j) {
                const double w = std::min<double>(j + 1, to) - std::max<double>(j, from);
                for (int c = 0; c < 3; ++c) {
                    sum[c] += w * horizontal[(static_cast<size_t>(j) * width + x) * 3 + c];
                }
                weight += w;
            }
            uint8_t* p = out.at(x, y);
            for (int c = 0; c < 3; ++c) {
                p[c] = static_cast<uint8_t>(std::clamp(std::lround(sum[c] / weight), 0L, 255L));
            }
            p[3] = 255;
        }
    }
    return out;
}

bool writePng(const fs::path& file, const ImageData& image) {
    fs::create_directories(file.parent_path());
    return stbi_write_png(cdp::pathToUtf8(file).c_str(), image.width, image.height, 4,
                          image.rgba.data(), image.width * 4) != 0;
}

bool readPng(const fs::path& file, ImageData& out) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load(cdp::pathToUtf8(file).c_str(), &w, &h, &channels, 4);
    if (!pixels) {
        return false;
    }
    out.resize(w, h);
    std::copy(pixels, pixels + static_cast<size_t>(w) * h * 4, out.rgba.begin());
    stbi_image_free(pixels);
    return true;
}

double meanDifference(const ImageData& a, const ImageData& b) {
    if (a.width != b.width || a.height != b.height) {
        return -1;
    }
    double sum = 0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 != 3) {
            sum += std::abs(static_cast<int>(a.rgba[i]) - static_cast<int>(b.rgba[i]));
        }
    }
    return sum / (static_cast<double>(a.width) * a.height * 3);
}

// ------------------------------------------------------------------ états du lecteur de CD

// Un état à photographier : modèle de vue et touche enfoncée localement
struct State {
    std::string name;
    ViewState view;
    std::string pressed;
};

ViewState restView() { return ViewState{}; }

// Appareil sous tension, rien d'allumé : afficheur actif (vide), touches utilisables
ViewState poweredView(const SceneLayout& layout) {
    ViewState view;
    view.power = true;
    view.lcdEnabled = true;
    view.volumeEnabled = true;
    view.volume = 50;
    view.eqEnabled = false;
    for (const ButtonLayout& button : layout.buttons) {
        view.buttons[button.name] = ButtonState{false, true, false};
    }
    return view;
}

// ------------------------------------------------------------------ contexte de rendu

struct Context {
    SceneLayout layout;
    Scene3dConfig config;
    GlWindow window;
    std::unique_ptr<SceneRenderer> renderer;
    int width{0}, height{0};
    Viewport viewport;
    std::string error;

    bool open(int w, int h) {
        WindowOptions options;
        options.hidden = true;
        options.width = w;
        options.height = h;
        options.samples = 4;
        if (!window.create(options, error)) {
            return false;
        }
        window.setVsync(false);
        window.pixelSize(width, height);
        if (width != w || height != h) {
            error = "la fenêtre cachée fait " + std::to_string(width) + "x" + std::to_string(height) +
                    " au lieu de " + std::to_string(w) + "x" + std::to_string(h);
            return false;
        }
        renderer = std::make_unique<SceneRenderer>(layout, config);
        if (!renderer->create(Quality::High, error)) {
            return false;
        }
        viewport = Viewport::fit(width, height, config.format);
        return true;
    }

    void close() {
        renderer.reset();
        window.destroy();
    }

    // Photographie un état, une fois les animations terminées. Un Animator neuf par état : le
    // résultat ne dépend pas de l'ordre des états.
    ImageData capture(const State& state) {
        Animator animator(config, true, true);   // mouvements réduits : états finaux, sans séquence de démarrage
        double clock = 100000;
        const ViewState rest = restView();
        animator.update(rest, "", clock);
        double renderAt = clock;
        if (state.pressed.empty()) {
            clock += 1;
            animator.update(state.view, "", clock);
            renderAt = clock + 20000;   // mise sous tension, fondus et popups terminés
        } else {
            animator.update(state.view, "", clock + 1);
            clock += 20000;
            animator.update(state.view, state.pressed, clock);
            renderAt = clock + 400;     // touche enfoncée à fond, avant l'anneau d'appui long
        }
        renderer->setCover(ImageData());
        renderer->setSpectrum({}, renderAt);
        const Camera camera(config.camera, config.format);
        renderer->render(state.view, animator, camera, viewport, renderAt);
        gl.Finish();
        ImageData image = window.readPixels();
        window.swap();
        return image;
    }
};

// ------------------------------------------------------------------ export d'une définition

struct Output {
    fs::path dir;
    Definition definition;
    double factor;          // pixels de cette définition par pixel de la référence
    ImageData rest;         // fond
    ImageData powered;      // appareil sous tension
    json elements = json::array();
    std::map<std::string, IRect> boxes;   // rectangle de chaque image, pour la vérification
    int written{0};
    bool ok{true};

    void write(const std::string& name, const ImageData& image) {
        const bool done = writePng(dir / (name + ".png"), image);
        ok = ok && done;
        written += done ? 1 : 0;
        if (!done) {
            std::fprintf(stderr, "ÉCHEC d'écriture : %s\n", (dir / (name + ".png")).string().c_str());
        }
    }
};

IRect scaled(const Rect& r, const Viewport& vp, double factor) {
    const double x0 = (vp.offsetX + r.x * vp.scale) * factor;
    const double y0 = (vp.offsetY + r.y * vp.scale) * factor;
    const double x1 = (vp.offsetX + (r.x + r.w) * vp.scale) * factor;
    const double y1 = (vp.offsetY + (r.y + r.h) * vp.scale) * factor;
    return {static_cast<int>(std::floor(x0)), static_cast<int>(std::floor(y0)),
            static_cast<int>(std::ceil(x1)) - static_cast<int>(std::floor(x0)),
            static_cast<int>(std::ceil(y1)) - static_cast<int>(std::floor(y0))};
}

const char* kNotExported[] = {
    "tiroir du lecteur de CD ouvert ou en mouvement (séquence d'éjection et de chargement)",
    "disque dans le tiroir",
    "texte de l'afficheur (écrit par l'interface 2D avec la matrice de caractères 5x7 du pack)",
    "colonnes de l'analyseur de spectre (dessinées par l'interface 2D dans le rectangle donné)",
    "pochette (contenu dynamique ; seul son cadre est donné)",
    "liste, texte et surlignage des fenêtres Bluetooth, code PIN et télécommande (cadres exportés)",
    "anneau d'appui long et compte à rebours d'extinction",
    "parallaxe de la caméra (image fixe, caméra au repos)",
};

} // namespace

// ------------------------------------------------------------------ programme

int main(int argc, char** argv) {
    fs::path ui, out;
    std::vector<std::string> finishes = {"champagne"};
    std::vector<std::string> aspectNames = {"16x9", "4x3"};
    std::vector<std::string> definitionNames = {"4k", "2k5", "fhd", "petit"};
    bool verify = false, list = false, debug = false;
    const auto split = [](const std::string& text) {
        std::vector<std::string> parts;
        std::stringstream stream(text);
        for (std::string item; std::getline(stream, item, ',');) {
            if (!item.empty()) {
                parts.push_back(item);
            }
        }
        return parts;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool more = i + 1 < argc;
        if (arg == "--ui" && more) {
            ui = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--sortie" && more) {
            out = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--finition" && more) {
            const std::string value = argv[++i];
            finishes = value == "toutes" ? std::vector<std::string>{"champagne", "argent", "noir", "acajou"}
                                         : split(value);
        } else if (arg == "--rapport" && more) {
            aspectNames = split(argv[++i]);
        } else if (arg == "--definition" && more) {
            definitionNames = split(argv[++i]);
        } else if (arg == "--verifier") {
            verify = true;
        } else if (arg == "--debug") {
            debug = true;
        } else if (arg == "--liste") {
            list = true;
        } else {
            std::fprintf(stderr,
                         "usage : export_2d --ui <dossier ui/> --sortie <dossier> [--finition "
                         "champagne,argent,noir,acajou|toutes] [--rapport 16x9,4x3] [--definition "
                         "4k,2k5,fhd,petit] [--verifier] [--liste]\n");
            return 2;
        }
    }
    if (list) {
        std::printf("Éléments non exportés (à dessiner par l'interface 2D) :\n");
        for (const char* item : kNotExported) {
            std::printf("  - %s\n", item);
        }
        return 0;
    }
    if (ui.empty() || out.empty()) {
        std::fprintf(stderr, "--ui et --sortie sont obligatoires\n");
        return 2;
    }

    // Le pack d'interface est lu dans le dossier source (service partagé)
#ifdef _WIN32
    _putenv_s("CDPLAT_IN3D_UI_SOURCE", cdp::pathToUtf8(ui).c_str());
#else
    setenv("CDPLAT_IN3D_UI_SOURCE", cdp::pathToUtf8(ui).c_str(), 1);
#endif
    std::ifstream in(ui / "appareils" / "cd" / "standard.json", std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    if (content.str().empty()) {
        std::fprintf(stderr, "appareils/cd/standard.json introuvable dans %s\n", ui.string().c_str());
        return 1;
    }

    int failures = 0, files = 0, skipped = 0;
    for (const std::string& finishName : finishes) {
        Finish finish = Finish::Champagne;
        if (!parseFinish(finishName, finish)) {
            std::fprintf(stderr, "finition inconnue : %s\n", finishName.c_str());
            return 2;
        }
        for (const Aspect& aspect : aspects()) {
            if (std::find(aspectNames.begin(), aspectNames.end(), aspect.name) == aspectNames.end()) {
                continue;
            }
            // Une exécution par taille rendue : la référence (les autres en sont déduites), puis
            // chaque taille rendue directement
            std::vector<std::vector<Definition>> runs;
            std::vector<Definition> reduced;
            for (const Definition& d : aspect.definitions) {
                if (std::find(definitionNames.begin(), definitionNames.end(), d.name) == definitionNames.end()) {
                    continue;
                }
                if (d.native) {
                    runs.push_back({d});
                } else {
                    reduced.push_back(d);
                }
            }
            if (!reduced.empty()) {
                // La plus grande sert de référence de rendu
                std::sort(reduced.begin(), reduced.end(),
                          [](const Definition& a, const Definition& b) { return a.width > b.width; });
                runs.insert(runs.begin(), reduced);
            }

            for (const std::vector<Definition>& run : runs) {
                Context context;
                std::string error;
                if (!parseSceneResources(content.str(), context.layout, context.config, error)) {
                    std::fprintf(stderr, "scene3d invalide : %s\n", error.c_str());
                    return 1;
                }
                context.config.finish = finish;
                context.config.textureDir = kFinishTextureFolder;
                applyFinishControls(context.layout, context.config);
                const Definition& reference = run.front();
                if (!context.open(reference.width, reference.height)) {
                    std::fprintf(stderr, "IGNORÉ %s %s %s : %s\n", finishName.c_str(),
                                 aspect.name.c_str(), reference.name.c_str(), context.error.c_str());
                    ++skipped;
                    context.close();
                    continue;
                }

                std::vector<Output> outputs;
                for (const Definition& d : run) {
                    Output o;
                    o.definition = d;
                    o.factor = static_cast<double>(d.width) / reference.width;
                    o.dir = out / "cd" / finishName / ("standard_" + aspect.name) / d.name;
                    outputs.push_back(std::move(o));
                }
                const auto each = [&](const ImageData& frame, const auto& action) {
                    for (Output& o : outputs) {
                        action(o, scaleTo(frame, o.definition.width, o.definition.height));
                    }
                };

                // Fond : appareil éteint ; puis appareil sous tension
                const State rest{"fond", restView(), ""};
                const ViewState poweredBase = poweredView(context.layout);
                const State powered{"allume", poweredBase, ""};
                each(context.capture(rest), [&](Output& o, const ImageData& frame) {
                    o.rest = frame;
                    o.write("fond", frame);
                });
                if (debug) {
                    // Le rendu est-il reproductible ? Deux photos du même état doivent être identiques
                    const ImageData first = context.capture(powered);
                    const ImageData second = context.capture(powered);
                    const IRect box = differenceBox(first, second, {0, 0, first.width, first.height});
                    int count = 0, largest = 0;
                    for (size_t i = 0; i < first.rgba.size(); ++i) {
                        const int d = std::abs(static_cast<int>(first.rgba[i]) - static_cast<int>(second.rgba[i]));
                        count += d != 0 ? 1 : 0;
                        largest = std::max(largest, d);
                    }
                    std::fprintf(stderr, "reproductibilité : zone %d,%d %dx%d, %d octets différents, écart max %d\n",
                                 box.x, box.y, box.w, box.h, count, largest);
                }
                each(context.capture(powered), [&](Output& o, const ImageData& frame) {
                    o.powered = frame;
                    const IRect box = differenceBox(frame, o.rest, {0, 0, frame.width, frame.height});
                    if (!box.empty()) {
                        o.write("allume", crop(frame, box));
                        o.boxes["allume"] = box;
                    }
                });

                // Touches : éteinte (= appareil sous tension), allumée, enfoncée, désactivée
                for (const ButtonLayout& button : context.layout.buttons) {
                    struct Variant { const char* suffix; bool on; bool enabled; bool pressed; };
                    const Variant variants[] = {{"on", true, true, false},
                                                {"enfonce", false, true, true},
                                                {"desactive", false, false, false}};
                    std::vector<std::vector<ImageData>> perOutput(outputs.size());
                    std::vector<std::string> suffixes;
                    for (const Variant& v : variants) {
                        ViewState view = poweredBase;
                        view.buttons[button.name] = ButtonState{v.on, v.enabled, false};
                        const State state{button.name + "_" + v.suffix, view, v.pressed ? button.name : ""};
                        const ImageData frame = context.capture(state);
                        suffixes.push_back(v.suffix);
                        for (size_t k = 0; k < outputs.size(); ++k) {
                            perOutput[k].push_back(scaleTo(frame, outputs[k].definition.width,
                                                           outputs[k].definition.height));
                        }
                    }
                    for (size_t k = 0; k < outputs.size(); ++k) {
                        Output& o = outputs[k];
                        IRect box;
                        for (size_t v = 0; v < perOutput[k].size(); ++v) {
                            const ImageData& frame = perOutput[k][v];
                            const IRect own = differenceBox(frame, o.powered, {0, 0, frame.width, frame.height});
                            if (debug) {
                                std::fprintf(stderr, "  %s_%s : zone %d,%d %dx%d\n", button.name.c_str(),
                                             suffixes[v].c_str(), own.x, own.y, own.w, own.h);
                            }
                            box = unite(box, own);
                        }
                        if (box.empty()) {
                            std::fprintf(stderr, "avertissement : la touche %s ne change pas d'aspect\n",
                                         button.name.c_str());
                            continue;
                        }
                        json states = json::object();
                        o.write(button.name + "_eteint", crop(o.powered, box));
                        states["eteint"] = button.name + "_eteint.png";
                        for (size_t v = 0; v < perOutput[k].size(); ++v) {
                            o.write(button.name + "_" + suffixes[v], crop(perOutput[k][v], box));
                            states[suffixes[v]] = button.name + "_" + suffixes[v] + ".png";
                        }
                        o.boxes[button.name] = box;
                        o.elements.push_back({{"nom", button.name}, {"type", "touche"},
                                              {"rect", toJson(box)}, {"etats", states}});
                    }
                }

                // Volume : la poignée à plusieurs positions (curseur ou bouton rotatif)
                if (context.layout.slider.present) {
                    const int steps[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
                    std::vector<std::vector<ImageData>> perOutput(outputs.size());
                    for (const int volume : steps) {
                        ViewState view = poweredBase;
                        view.volume = volume;
                        const ImageData frame = context.capture({"volume", view, ""});
                        for (size_t k = 0; k < outputs.size(); ++k) {
                            perOutput[k].push_back(scaleTo(frame, outputs[k].definition.width,
                                                           outputs[k].definition.height));
                        }
                    }
                    for (size_t k = 0; k < outputs.size(); ++k) {
                        Output& o = outputs[k];
                        IRect box;
                        for (const ImageData& frame : perOutput[k]) {
                            box = unite(box, differenceBox(frame, perOutput[k][5], {0, 0, frame.width, frame.height}));
                        }
                        if (box.empty()) {
                            continue;
                        }
                        json positions = json::array();
                        for (size_t v = 0; v < perOutput[k].size(); ++v) {
                            char name[32];
                            std::snprintf(name, sizeof(name), "volume_%03d", steps[v]);
                            o.write(name, crop(perOutput[k][v], box));
                            positions.push_back({{"volume", steps[v]}, {"fichier", std::string(name) + ".png"}});
                        }
                        o.boxes["volume"] = box;
                        o.elements.push_back(
                            {{"nom", "volume"}, {"type", context.layout.slider.rotary ? "rotatif" : "curseur"},
                             {"rect", toJson(box)}, {"positions", positions}});
                    }
                }

                // Fenêtres Bluetooth, code PIN et télécommande : le cadre seulement
                struct Popup { const char* name; int which; };
                for (const Popup& popup : {Popup{"popup_bluetooth", 0}, Popup{"popup_pin", 1}, Popup{"popup_ir", 2}}) {
                    ViewState view = poweredBase;
                    view.btVisible = popup.which == 0;
                    view.pinVisible = popup.which == 1;
                    view.irVisible = popup.which == 2;
                    const ImageData frame = context.capture({popup.name, view, ""});
                    each(frame, [&](Output& o, const ImageData& scaledFrame) {
                        const IRect box = differenceBox(scaledFrame, o.powered, {0, 0, scaledFrame.width, scaledFrame.height});
                        if (box.empty()) {
                            return;
                        }
                        o.write(popup.name, crop(scaledFrame, box));
                        o.boxes[popup.name] = box;
                        o.elements.push_back({{"nom", popup.name}, {"type", "popup"},
                                              {"rect", toJson(box)}, {"fichier", std::string(popup.name) + ".png"}});
                    });
                }

                // Vérification : tout allumé d'un coup, recomposé depuis les fichiers écrits
                ImageData allOn;
                if (verify) {
                    ViewState view = poweredBase;
                    for (auto& entry : view.buttons) {
                        entry.second.on = true;
                    }
                    view.volume = 100;
                    allOn = context.capture({"tout_allume", view, ""});
                }

                for (size_t k = 0; k < outputs.size(); ++k) {
                    Output& o = outputs[k];
                    // Zones données à l'interface 2D (rectangles en pixels de l'image)
                    json zones = json::object();
                    const auto zone = [&](const char* name, const Rect& r) {
                        zones[name] = toJson(scaled(r, context.viewport, o.factor));
                    };
                    zone("afficheur", context.layout.lcdFrame);
                    zone("afficheur_haut", context.layout.lcdTop);
                    zone("afficheur_bas", context.layout.lcdBottom);
                    zone("analyseur", context.layout.equalizer);
                    zone("pochette", context.layout.coverFrame);
                    zone("popup_bluetooth", context.layout.btPopup);
                    zone("popup_ir", context.layout.irPopup);
                    zone("volume_zone", context.layout.slider.zone);
                    json notExported = json::array();
                    for (const char* item : kNotExported) {
                        notExported.push_back(item);
                    }
                    json description = {
                        {"version", 1},
                        {"appareil", "cd"},
                        {"format", "standard"},
                        {"finition", finishName},
                        {"rapport", aspect.name},
                        {"definition", {{"nom", o.definition.name}, {"largeur", o.definition.width},
                                        {"hauteur", o.definition.height}, {"rendue_directement", o.definition.native}}},
                        {"scene", {{"largeur", context.config.format.width}, {"hauteur", context.config.format.height}}},
                        {"echelle", context.viewport.scale * o.factor},
                        {"fond", "fond.png"},
                        {"sous_tension", {{"fichier", "allume.png"}, {"rect", o.boxes.count("allume") ? toJson(o.boxes["allume"]) : json()}}},
                        {"zones", zones},
                        {"elements", o.elements},
                        {"non_exporte", notExported},
                    };
                    {
                        std::ofstream file(o.dir / "description.json", std::ios::binary);
                        file << description.dump(2) << "\n";
                    }
                    files += o.written + 1;
                    std::printf("%s %s %s/%s : %d images\n", finishName.c_str(), "cd", aspect.name.c_str(),
                                o.definition.name.c_str(), o.written);

                    if (verify) {
                        // Recompose : fond, mise sous tension, puis chaque touche allumée
                        ImageData composed;
                        ImageData piece;
                        bool loaded = readPng(o.dir / "fond.png", composed);
                        if (loaded && o.boxes.count("allume") && readPng(o.dir / "allume.png", piece)) {
                            paste(composed, piece, o.boxes["allume"].x, o.boxes["allume"].y);
                        }
                        for (const json& element : o.elements) {
                            if (element["type"] != "touche") {
                                continue;
                            }
                            const std::string name = element["nom"];
                            if (readPng(o.dir / (name + "_on.png"), piece)) {
                                paste(composed, piece, o.boxes[name].x, o.boxes[name].y);
                            }
                        }
                        if (o.boxes.count("volume") && readPng(o.dir / "volume_100.png", piece)) {
                            paste(composed, piece, o.boxes["volume"].x, o.boxes["volume"].y);
                        }
                        const ImageData expected = scaleTo(allOn, o.definition.width, o.definition.height);
                        const double difference = meanDifference(composed, expected);
                        if (debug) {
                            // Image des écarts, amplifiée, pour voir ce que les éléments ne couvrent pas
                            ImageData delta;
                            delta.resize(expected.width, expected.height);
                            for (size_t i = 0; i < delta.rgba.size(); ++i) {
                                const int d = std::abs(static_cast<int>(composed.rgba[i]) -
                                                       static_cast<int>(expected.rgba[i]));
                                delta.rgba[i] = i % 4 == 3 ? 255 : static_cast<uint8_t>(std::min(255, d * 8));
                            }
                            writePng(o.dir / "_ecart.png", delta);
                            writePng(o.dir / "_recompose.png", composed);
                            writePng(o.dir / "_attendu.png", expected);
                        }
                        std::printf("  vérification : écart moyen %.4f / 255\n", difference);
                        if (!loaded || difference < 0 || difference > 0.1) {
                            std::fprintf(stderr, "ÉCHEC de la vérification (%s %s %s)\n", finishName.c_str(),
                                         aspect.name.c_str(), o.definition.name.c_str());
                            ++failures;
                        }
                    }
                    if (!o.ok) {
                        ++failures;
                    }
                }
                context.close();
            }
        }
    }
    GlWindow::quit();
    std::printf("%d fichiers, %d échec(s)\n", files, failures);
    if (files == 0 && skipped > 0) {
        return 77;   // aucun contexte OpenGL ES 2.0 : test ignoré
    }
    return failures == 0 ? 0 : 1;
}
