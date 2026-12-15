// Exporte les éléments 2D de l'interface 3D, pour l'interface 2D en framebuffer (Raspberry Pi).
//
// Outil de développement : il n'est ni livré ni installé. Il rend la façade de chaque appareil (lecteur
// de CD, tuner de web radios, lecteur USB) avec le vrai moteur de rendu, hors écran, dans chaque état
// utile, puis enregistre :
//   - fond.png          la façade au repos, appareil éteint (afficheur éteint, touches éteintes) ;
//   - allume.png        ce qui change à la mise sous tension (afficheur allumé, touches actives) ;
//   - <touche>_<état>   chaque touche éteinte, allumée, enfoncée ou désactivée ;
//   - volume_NNN.png    la poignée du volume (curseur ou bouton rotatif) à plusieurs positions ;
//   - popup_*.png       la façade avec chaque fenêtre ouverte ;
//   - recul.png, tiroir_ouvert*.png   (lecteur de CD) images entières du lecteur reculé et tourné, tiroir
//                       rentré, sorti, puis sorti avec un disque : images fixes de transition ;
//   - description.json  rectangles (en pixels de l'image), états et fichiers de chaque élément.
// Un seul appareil est affiché à la fois, en plein écran (la mise en page est étendue à la proportion
// de l'écran, sans bandes), en paysage ou en portrait. Chaque image est un rectangle recadré de
// l'image complète : la poser au bon endroit sur « fond » redonne le rendu 3D (voir --verifier).
// L'image 4K est la référence ; les définitions plus petites en sont déduites par réduction (moyenne
// par surface), sauf les petits écrans (1024 x 600, 1024 x 768), rendus directement à leur taille.
//
// Usage : export_2d --ui <dossier ui/> --sortie <dossier> [--appareil cd,tuner,usb] [--facade 1,2,3]
//                   [--finition champagne,argent,noir,acajou|toutes] [--orientation paysage,portrait]
//                   [--rapport 16x9,4x3] [--definition 4k,2k5,fhd,petit] [--verifier] [--liste]
#include "../plugins/common/gles_core/finish.h"
#include "../plugins/common/gles_core/gl.h"
#include "../plugins/common/gles_core/gl_window.h"
#include "../plugins/common/gles_core/layout_fit.h"
#include "../plugins/common/gles_core/quality.h"
#include "../plugins/common/gles_core/ui_settings.h"
#include "../plugins/player_champagne_gles/core/animator.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "../plugins/player_champagne_gles/core/view_state.h"
#include "../plugins/player_champagne_gles/render/scene.h"
#include "../plugins/common/ui_pack/ui_pack.h"
#include "../core/platform_paths.h"

#ifdef CDP_EXPORT_RADIO
#include "../plugins/radio_gles/render/radio_scene.h"
#include "../radio/surface/radio_layout.h"
#endif
#ifdef CDP_EXPORT_USB
#include "../plugins/usb_gles/render/usb_scene.h"
#include "../usb/surface/key_sequence.h"
#include "../usb/surface/usb_layout.h"
#endif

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
#include <functional>
#include <map>
#include <memory>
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

// Le 4K sert de référence ; 2,5K et Full HD en sont déduits. Le petit écran (1024 x 600 en 16/9,
// 1024 x 768 en 4/3) est rendu directement : sa proportion n'est pas exactement celle du grand écran.
// En portrait, largeur et hauteur sont échangées.
std::vector<Definition> definitionsFor(const std::string& aspect, bool portrait) {
    std::vector<Definition> list;
    if (aspect == "16x9") {
        list = {{"4k", 3840, 2160, false}, {"2k5", 2560, 1440, false}, {"fhd", 1920, 1080, false},
                {"petit", 1024, 600, true}};
    } else if (aspect == "4x3") {
        list = {{"4k", 2880, 2160, false}, {"2k5", 1920, 1440, false}, {"fhd", 1440, 1080, false},
                {"petit", 1024, 768, true}};
    }
    if (portrait) {
        for (Definition& d : list) {
            std::swap(d.width, d.height);
        }
    }
    return list;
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
    // Le rendu du GPU varie d'un niveau d'une image à l'autre : on l'ignore
    const auto differs = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= a.width || y >= a.height) {
            return false;
        }
        const uint8_t* pa = a.at(x, y);
        const uint8_t* pb = b.at(x, y);
        return std::abs(pa[0] - pb[0]) > kNoise || std::abs(pa[1] - pb[1]) > kNoise ||
               std::abs(pa[2] - pb[2]) > kNoise;
    };
    const auto neighbours = [&](int x, int y) {
        int count = 0;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                count += differs(x + dx, y + dy) ? 1 : 0;
            }
        }
        return count;
    };
    for (int y = std::max(0, limit.y); y < y1; ++y) {
        for (int x = std::max(0, limit.x); x < x1; ++x) {
            // Un ou deux pixels qui scintillent seuls (bord d'un bouton rond, par exemple) ne sont pas une
            // vraie différence : sinon ils étendent le rectangle d'une pièce jusqu'à eux. Une vraie
            // différence en a au moins quatre dans un carré de 5x5.
            if (differs(x, y) && neighbours(x, y) >= 4) {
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


// ------------------------------------------------------------------ appareils

// État voulu, indépendant de l'appareil : chaque appareil le traduit en son propre modèle de vue
struct Spec {
    bool power{false};
    bool allOn{false};          // toutes les touches allumées (vérification)
    std::string on;             // touche allumée
    std::string disabled;       // touche désactivée
    std::string pressed;        // touche enfoncée
    int volume{50};
    int popup{-1};              // indice dans Device::popups()
    // Éléments animés par l'interface 2D (pièces d'animation)
    double vuLeft{-20}, vuRight{-20};   // aiguilles des vumètres, en dB (-20 à +3)
    double dial{0};                     // aiguille du cadran, 0 à 1
    double quality{0};                  // qualité de réception : barre de voyants et barres du signal
    int spectrum{-1};                   // lignes allumées de chaque colonne du spectre ; -1 : aucun
    double tray{-1};                    // tiroir du lecteur de CD : sortie de 0 à 1 ; -1 : fermé, séquence au repos
    double recoil{0};                   // recul du lecteur de CD (0 : de face, 1 : reculé et tourné)
    bool disc{false};                   // disque posé dans le tiroir sorti
};

// Zone où une aiguille se déplace : vumètre (valeur en dB) ou cadran (position de 0 à 1)
struct NeedleRegion {
    std::string name;
    bool vu{true};
    bool right{false};
    Rect rect;
};

// Zone de cellules (spectre, barre de voyants, barres du signal) allumées une à une
struct CellRegion {
    std::string name;
    Rect rect;
};

// Fenêtre OpenGL cachée, de la taille exacte de l'image à produire
struct Gpu {
    GlWindow window;
    int width{0}, height{0};

    bool open(int w, int h, std::string& error) {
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
        return true;
    }
    ImageData grab() {
        gl.Finish();
        ImageData image = window.readPixels();
        window.swap();
        return image;
    }
};

class Device {
public:
    virtual ~Device() = default;
    virtual std::string id() const = 0;
    virtual std::vector<int> facades() const { return {1}; }
    // Charge la mise en page de l'orientation voulue et l'étend à la proportion `aspect` (largeur /
    // hauteur) de l'écran. false + `error` : cette variante n'existe pas.
    virtual bool prepare(const fs::path& ui, Finish finish, int facade, bool portrait, float aspect,
                         std::string& error) = 0;
    virtual bool open(int width, int height, std::string& error) = 0;
    virtual void close() = 0;
    virtual ImageData capture(const Spec& spec) = 0;
    virtual std::vector<std::string> buttons() const = 0;
    virtual std::vector<std::string> popups() const = 0;
    // Autres états de l'appareil sous tension, exportés comme des pièces (nom du fichier, état)
    virtual std::vector<std::pair<std::string, Spec>> stateFrames() const { return {}; }
    // Rectangles que l'interface 2D doit connaître, convertis en pixels par `screen`
    virtual json zones(const std::function<IRect(const Rect&)>& screen) const = 0;
    virtual const Viewport& viewport() const = 0;
    virtual SceneFormat scene() const = 0;
    virtual std::vector<std::string> notExported() const = 0;
    // Afficheurs dont le contenu est dessiné par l'interface 2D : les images en gardent le fond éteint
    virtual std::vector<Rect> dynamicRects() const = 0;
    virtual std::vector<NeedleRegion> needles() const { return {}; }
    virtual std::vector<CellRegion> cells() const { return {}; }
    virtual int spectrumRows() const { return 0; }
};

// ---- Lecteur de CD

// Étend la mise en page du lecteur de CD à la proportion de l'écran (plein écran, sans bandes) : les
// rangées s'écartent, rien n'est déformé. Même idée que le tuner et le lecteur USB (layout_fit.h).
void fitCdLayout(SceneLayout& layout, Scene3dConfig& config, SceneFormat target) {
    const SceneFormat base = config.format;
    std::vector<Rect*> items;
    for (ButtonLayout& button : layout.buttons) {
        items.push_back(&button.rect);
    }
    if (layout.slider.present) {
        items.push_back(&layout.slider.zone);
        items.push_back(&layout.slider.groove);
    }
    for (Rect* r : {&layout.lcdFrame, &layout.lcdTop, &layout.lcdBottom, &layout.equalizer,
                    &layout.coverFrame, &config.facadeShape.drawer}) {
        items.push_back(r);
    }
    // Trois rangées : sources, tiroir et volume en haut ; afficheurs au milieu (avec la touche
    // Bluetooth) ; touches de transport en bas. La première reste en haut, la dernière en bas, celle
    // du milieu au centre de l'espace gagné. Un élément posé dans un afficheur reste avec lui.
    const float extraX = std::max(0.0f, target.width - base.width);
    const float extraY = std::max(0.0f, target.height - base.height);
    const Rect middle = layout.lcdFrame;
    const Rect lcdBefore = layout.lcdTop;
    std::vector<float> shifts;
    for (const Rect* r : items) {
        const float cy = r->cy();
        shifts.push_back(extraY * (cy < middle.y ? 0.0f : cy <= middle.y + middle.h ? 0.5f : 1.0f));
    }
    for (size_t i = 0; i < items.size(); ++i) {
        items[i]->x += extraX / 2;
        items[i]->y += shifts[i];
    }
    // Le texte suit son afficheur ; les fenêtres restent au centre de la scène agrandie
    const float lcdDx = layout.lcdTop.x - lcdBefore.x, lcdDy = layout.lcdTop.y - lcdBefore.y;
    layout.msg1.x += lcdDx;
    layout.msg1.y += lcdDy;
    layout.msg2.x += lcdDx;
    layout.msg2.y += lcdDy;
    for (Rect* popup : {&layout.btPopup, &layout.irPopup}) {
        popup->x += extraX / 2;
        popup->y += extraY / 2;
    }
    for (Point& line : layout.btLines) {
        line.x += extraX / 2;
        line.y += extraY / 2;
    }
    config.format = {std::max(base.width, target.width), std::max(base.height, target.height)};
}

// Disposition portrait du lecteur de CD (600 x 1024), qui n'existe pas dans l'application : de haut en
// bas le tiroir, les trois sources, (Bluetooth, EQ, volume), l'afficheur, la pochette, puis deux rangées
// de touches. Les tailles de tous les éléments sont celles du paysage, seules les positions changent ;
// l'afficheur et l'analyseur sont rétrécis à la largeur utile.
void makeCdPortrait(SceneLayout& layout, Scene3dConfig& config) {
    constexpr float left = 40.0f, usable = 520.0f;
    const auto place = [&](const char* name, float x, float y) {
        for (ButtonLayout& button : layout.buttons) {
            if (button.name == name) {
                button.rect.x = x;
                button.rect.y = y;
            }
        }
    };
    config.format = {600.0f, 1024.0f};
    config.facadeShape.drawer = {left, config.facadeShape.drawer.y, usable, config.facadeShape.drawer.h};
    place("usb", left, 176);
    place("tuner", left + (usable - 106) / 2, 176);
    place("cd", left + usable - 106, 176);
    place("bluetooth", left, 246);
    place("eq", left + 80, 259);
    layout.slider.zone = {left + usable - 56, 238, 56, 96};
    layout.slider.groove = {layout.slider.zone.x + 25, 248, 6, 76};
    // Afficheur : même rapport interne qu'en paysage, largeur réduite
    const Rect oldFrame = layout.lcdFrame;
    const Rect oldEq = layout.equalizer;
    const float lcdY = 344;
    const float shrink = oldFrame.w - usable;
    layout.lcdFrame = {left, lcdY, usable, oldFrame.h};
    layout.lcdTop = {left, lcdY, usable, layout.lcdTop.h};
    layout.lcdBottom = {left, lcdY + layout.lcdTop.h, usable, layout.lcdBottom.h};
    layout.msg1 = {left + (layout.msg1.x - oldFrame.x), lcdY + (layout.msg1.y - oldFrame.y)};
    layout.msg2 = {left + (layout.msg2.x - oldFrame.x), lcdY + (layout.msg2.y - oldFrame.y)};
    layout.equalizer = {left + (oldEq.x - oldFrame.x), lcdY + (oldEq.y - oldFrame.y), oldEq.w - shrink, oldEq.h};
    layout.coverFrame.x = (600.0f - layout.coverFrame.w) / 2;
    layout.coverFrame.y = lcdY + oldFrame.h + 24;
    const float rowOne = layout.coverFrame.y + layout.coverFrame.h + 24;
    const float rowTwo = rowOne + 110;
    place("eject", left, rowOne);
    place("previous", left + 143, rowOne);
    place("play", left + 287, rowOne);
    place("next", left + 430, rowOne);
    place("stop", left, rowTwo);
    place("mute", left + 215, rowTwo);
    place("power", left + 430, rowTwo);
    // Fenêtres Bluetooth et télécommande : même hauteur, largeur réduite, centrées sous les sources
    const Rect oldBt = layout.btPopup;
    layout.btPopup = {left, 300, usable, oldBt.h};
    for (Point& line : layout.btLines) {
        line.x += layout.btPopup.x - oldBt.x;
        line.y += layout.btPopup.y - oldBt.y;
    }
    const Rect oldIr = layout.irPopup;
    const float irScale = usable / oldIr.w;
    layout.irPopup = {left, 300, usable, oldIr.h * irScale};
}

class CdDevice : public Device {
public:
    std::string id() const override { return "cd"; }

    bool prepare(const fs::path& ui, Finish finish, int, bool portrait, float aspect,
                 std::string& error) override {
        std::ifstream in(ui / "appareils" / "cd" / "standard.json", std::ios::binary);
        std::ostringstream content;
        content << in.rdbuf();
        if (!parseSceneResources(content.str(), layout_, config_, error)) {
            error = "scene3d invalide : " + error;
            return false;
        }
        config_.finish = finish;
        config_.textureDir = kFinishTextureFolder;
        if (portrait) {
            makeCdPortrait(layout_, config_);
        }
        applyFinishControls(layout_, config_);
        fitCdLayout(layout_, config_, fitFormat(config_.format, aspect));
        return true;
    }

    bool open(int width, int height, std::string& error) override {
        if (!gpu_.open(width, height, error)) {
            return false;
        }
        if (!rebuild(error)) {
            return false;
        }
        viewport_ = Viewport::fit(gpu_.width, gpu_.height, config_.format);
        return true;
    }

    // Le spectre garde une mémoire de chute : un renderer neuf redonne un état sans histoire
    bool rebuild(std::string& error) {
        renderer_.reset();
        renderer_ = std::make_unique<SceneRenderer>(layout_, config_);
        return renderer_->create(Quality::High, error);
    }

    void close() override {
        renderer_.reset();
        gpu_.window.destroy();
    }

    ImageData capture(const Spec& spec) override {
        if (dirty_) {
            std::string error;
            rebuild(error);
            dirty_ = false;
        }
        dirty_ = spec.spectrum >= 0;
        ViewState view;
        if (spec.power) {
            view.power = true;
            view.eqEnabled = true;
            view.lcdEnabled = true;
            view.volumeEnabled = true;
            view.volume = spec.volume;
            for (const ButtonLayout& button : layout_.buttons) {
                view.buttons[button.name] = ButtonState{spec.allOn || button.name == spec.on,
                                                        button.name != spec.disabled, false};
            }
            view.btVisible = spec.popup == 0;
            view.pinVisible = spec.popup == 1;
            view.irVisible = spec.popup == 2;
        }
        // Un Animator neuf par état, en mouvements réduits : états finaux, sans séquence de démarrage
        // ni tiroir ; le résultat ne dépend pas de l'ordre des états
        Animator animator(config_, true, true);
        if (spec.tray >= 0) {
            // Tiroir et recul imposés (sans jouer la séquence de mise sous tension)
            CdTrayPose pose;
            pose.slide = static_cast<float>(spec.tray);
            pose.discLanding = 1.0f;
            pose.discVisible = spec.disc;
            animator.forceSequencePose(static_cast<float>(spec.recoil), pose);
        }
        double clock = 100000;
        animator.update(ViewState{}, "", clock);
        double renderAt = clock;
        if (spec.pressed.empty()) {
            clock += 1;
            animator.update(view, "", clock);
            renderAt = clock + 20000;
        } else {
            animator.update(view, "", clock + 1);
            clock += 20000;
            animator.update(view, spec.pressed, clock);
            renderAt = clock + 400;   // touche enfoncée à fond, avant l'anneau d'appui long
        }
        renderer_->setCover(ImageData());
        renderer_->setSpectrum(spec.spectrum >= 0 ? std::vector<int>(256, spec.spectrum) : std::vector<int>{}, renderAt);
        const Camera camera(config_.camera, config_.format);
        renderer_->render(view, animator, camera, viewport_, renderAt);
        return gpu_.grab();
    }

    std::vector<std::string> buttons() const override {
        std::vector<std::string> names;
        for (const ButtonLayout& button : layout_.buttons) {
            names.push_back(button.name);
        }
        return names;
    }
    std::vector<std::string> popups() const override { return {"popup_bluetooth", "popup_pin", "popup_ir"}; }
    std::vector<std::pair<std::string, Spec>> stateFrames() const override {
        // Séquence de chargement, images entières : lecteur reculé tiroir rentré, tiroir sorti, puis tiroir
        // sorti avec un disque. Vu de face, le tiroir ne montre que sa façade : son plateau ne se voit
        // que lecteur tourné.
        std::vector<std::pair<std::string, Spec>> frames;
        Spec spec;
        spec.power = true;
        spec.recoil = 1;
        spec.tray = 0;
        frames.push_back({"recul", spec});
        spec.tray = 1;
        frames.push_back({"tiroir_ouvert", spec});
        spec.disc = true;
        frames.push_back({"tiroir_ouvert_disque", spec});
        return frames;
    }

    json zones(const std::function<IRect(const Rect&)>& screen) const override {
        json zones = json::object();
        const auto put = [&](const char* name, const Rect& r) { zones[name] = toJson(screen(r)); };
        put("afficheur", layout_.lcdFrame);
        put("afficheur_haut", layout_.lcdTop);
        put("afficheur_bas", layout_.lcdBottom);
        put("analyseur", layout_.equalizer);
        put("pochette", layout_.coverFrame);
        put("popup_bluetooth", layout_.btPopup);
        put("popup_ir", layout_.irPopup);
        put("volume_zone", layout_.slider.zone);
        put("tiroir", config_.facadeShape.drawer);
        return zones;
    }
    std::vector<Rect> dynamicRects() const override { return {}; }
    std::vector<CellRegion> cells() const override { return {{"analyseur", layout_.equalizer}}; }
    int spectrumRows() const override { return layout_.equalizerRows; }
    const Viewport& viewport() const override { return viewport_; }
    SceneFormat scene() const override { return config_.format; }
    std::vector<std::string> notExported() const override {
        return {"images intermédiaires du mouvement du tiroir et de la descente du disque (seuls le recul, le tiroir sorti et le disque posé sont exportés)",
                "texte de l'afficheur (écrit par l'interface 2D avec la matrice de caractères 5x7 du pack)",
                "hauteur de chaque colonne de l'analyseur (l'interface 2D allume les cellules données dans description.json)",
                "pochette (contenu dynamique ; seul son cadre est donné)",
                "liste, texte et surlignage des fenêtres Bluetooth, code PIN et télécommande (cadres exportés)",
                "anneau d'appui long et compte à rebours d'extinction",
                "parallaxe de la caméra (image fixe, caméra au repos)"};
    }

private:
    SceneLayout layout_;
    Scene3dConfig config_;
    bool dirty_{false};
    Gpu gpu_;
    std::unique_ptr<SceneRenderer> renderer_;
    Viewport viewport_;
};

// Les mises en page portrait de l'application (téléphone, 460 x 1000) n'ont que deux onglets, USB et
// RADIO, car l'application Android n'a pas de lecteur de CD. L'interface framebuffer a les trois
// appareils : l'outil les passe à trois onglets de même largeur (le CD à droite) pour que la touche CD
// existe aussi en portrait.
json withCdTab(const std::string& source, bool radio, int facade) {
    json root = json::parse(source, nullptr, false);
    if (!root.is_object()) {
        return root;
    }
    const auto retab = [](json& usb, json& other, json& cd) {
        usb["rect"] = {12, 18, 120, 52};
        other["rect"] = {140, 18, 120, 52};
        cd = other;
        cd["rect"] = {268, 18, 120, 52};
    };
    if (radio) {
        json& elements = root["facades"][std::to_string(facade)]["elements"];
        if (elements.contains("usb") && elements.contains("radio") && !elements.contains("cd")) {
            json cd;
            retab(elements["usb"], elements["radio"], cd);
            cd["commande"] = "cd";
            cd["texte"] = "@commun.legende.cd";
            elements["cd"] = cd;
        }
    } else if (root.contains("elements") && root["elements"].is_array()) {
        json* usb = nullptr;
        json* other = nullptr;
        bool hasCd = false;
        for (json& e : root["elements"]) {
            const std::string command = e.value("commande", "");
            if (command == "source") usb = &e;
            if (command == "switch:radio") other = &e;
            if (command == "switch:cd") hasCd = true;
        }
        if (usb && other && !hasCd) {
            json cd;
            retab(*usb, *other, cd);
            cd["id"] = "bascule-cd";
            cd["commande"] = "switch:cd";
            cd["texte"] = "@commun.legende.cd";
            root["elements"].push_back(cd);
        }
    }
    return root;
}

#ifdef CDP_EXPORT_RADIO
// ---- Tuner de web radios

const char* radioKindName(radio3d::Kind kind) {
    using K = radio3d::Kind;
    switch (kind) {
    case K::Key: return "touche";
    case K::PresetKey: return "touche_memoire";
    case K::Knob: return "bouton_rotatif";
    case K::RoundButton: return "bouton_rond";
    case K::Led: return "voyant";
    case K::LedBar: return "barre_voyants";
    case K::Lcd: return "afficheur";
    case K::Logo: return "logo";
    case K::VuMeter: return "vu_metre";
    case K::Dial: return "cadran";
    case K::Engraving: return "gravure";
    case K::Plate: return "plaque";
    case K::Screw: return "vis";
    case K::Network: return "indicateur_reseau";
    case K::StreamFlags: return "indicateur_flux";
    case K::VolumeValue: return "valeur_volume";
    case K::Slider: return "curseur_volume";
    }
    return "?";
}

class RadioDevice : public Device {
public:
    std::string id() const override { return "tuner"; }
    std::vector<int> facades() const override { return {1, 2, 3}; }

    bool prepare(const fs::path&, Finish finish, int facade, bool portrait, float aspect,
                 std::string& error) override {
        const std::string& builtIn = portrait ? radio3d::builtInPortraitLayoutJson() : radio3d::builtInLayoutJson();
        std::string source = portrait ? builtIn : cdpack::sharedText("appareils/tuner/standard.json");
        if (source.empty()) {
            source = builtIn;
        }
        if (portrait) {
            source = withCdTab(source, true, facade).dump();
        }
        if (!radio3d::parseFacadeLayout(source, facade, layout_, error) &&
            !radio3d::parseFacadeLayout(builtIn, facade, layout_, error)) {
            return false;
        }
        layout_.fitTo(fitFormat(layout_.format, aspect));
        style_.finish = finish;
        style_.textureDir = kFinishTextureFolder;
        return true;
    }

    bool open(int width, int height, std::string& error) override {
        if (!gpu_.open(width, height, error)) {
            return false;
        }
        if (!rebuild(error)) {
            return false;
        }
        viewport_ = Viewport::fit(gpu_.width, gpu_.height, layout_.format);
        return true;
    }

    bool rebuild(std::string& error) {
        renderer_.reset();
        renderer_ = std::make_unique<radio3d::RadioRenderer>(layout_, style_);
        return renderer_->create(Quality::High, error);
    }

    void close() override {
        renderer_.reset();
        gpu_.window.destroy();
    }

    ImageData capture(const Spec& spec) override {
        if (dirty_) {
            std::string error;
            rebuild(error);
            dirty_ = false;
        }
        dirty_ = spec.spectrum >= 0;
        webradio::RadioView view;
        view.power = spec.power;
        view.volume = spec.volume;
        view.splash = true;   // afficheur sans texte : le contenu est dessiné par l'interface 2D
        view.vuLeftDb = spec.vuLeft;
        view.vuRightDb = spec.vuRight;
        view.dialPosition = spec.dial;
        view.quality = spec.quality;
        if (spec.spectrum >= 0) {
            view.spectrum.assign(256, spec.spectrum);
        }
        if (spec.power) {
            for (const std::string& name : buttons()) {
                view.buttons[name] = webradio::ButtonView{name == spec.pressed, spec.allOn || name == spec.on,
                                                          name != spec.disabled};
            }
            view.countries.visible = spec.popup == 0;
            view.search.visible = spec.popup == 1;
            view.decoder.visible = spec.popup == 2;
        }
        const Camera camera(packCamera(), layout_.format);
        renderer_->render(view, camera, viewport_, 100000);
        renderer_->render(view, camera, viewport_, 101000);
        return gpu_.grab();
    }

    std::vector<std::string> buttons() const override {
        std::vector<std::string> names;
        for (const radio3d::Element& e : layout_.elements) {
            const bool control = e.kind == radio3d::Kind::Key || e.kind == radio3d::Kind::PresetKey ||
                                 e.kind == radio3d::Kind::RoundButton;
            if (control && !e.command.empty() &&
                std::find(names.begin(), names.end(), e.command) == names.end()) {
                names.push_back(e.command);
            }
        }
        return names;
    }
    std::vector<std::string> popups() const override { return {"popup_pays", "popup_recherche", "popup_decodeur"}; }

    json zones(const std::function<IRect(const Rect&)>& screen) const override {
        json list = json::array();
        for (const radio3d::Element& e : layout_.elements) {
            if (e.kind == radio3d::Kind::Screw || e.kind == radio3d::Kind::Engraving) {
                continue;
            }
            list.push_back({{"id", e.id}, {"type", radioKindName(e.kind)}, {"commande", e.command},
                            {"rect", toJson(screen(e.rect))}});
        }
        json out = {{"elements_de_la_mise_en_page", list}};
        if (const radio3d::Element* lcd = layout_.first(radio3d::Kind::Lcd)) {
            // Afficheur à matrice de points (caractères 5x7, un point d'écart) : ordonnées relatives à la
            // fenêtre ; « point » est le pas des points en pixels de la scène
            const radio3d::LcdLayout& l = layout_.lcd;
            json lines = json::object();
            const auto line = [&](const char* name, float y, float dot) {
                if (y >= 0) {
                    lines[name] = {{"y", y}, {"point", dot}};
                }
            };
            line("etat", l.state, l.stateDot);
            line("nom", l.name, l.nameDot);
            line("titre", l.title, l.titleDot);
            line("titre2", l.title2, l.titleDot);
            line("tampon", l.buffer, l.stateDot * 0.9f);
            line("details", l.details, l.detailsDot);
            out["afficheur"] = {{"rect", toJson(screen(lcd->rect))},
                                {"echelle_scene", viewport_.scale},
                                {"marge", l.margin},
                                {"texte_gauche", l.textLeft},
                                {"couleur", {layout_.lcdColor.r * 255, layout_.lcdColor.g * 255, layout_.lcdColor.b * 255}},
                                {"lignes", lines}};
        }
        return out;
    }
    std::vector<NeedleRegion> needles() const override {
        std::vector<NeedleRegion> list;
        for (const radio3d::Element& e : layout_.elements) {
            if (e.kind == radio3d::Kind::VuMeter) {
                list.push_back({e.id, true, e.role == "droite", e.rect});
            } else if (e.kind == radio3d::Kind::Dial) {
                list.push_back({e.id, false, false, e.rect});
            }
        }
        return list;
    }
    std::vector<CellRegion> cells() const override {
        std::vector<CellRegion> list;
        if (const radio3d::Element* lcd = layout_.first(radio3d::Kind::Lcd)) {
            const auto inside = [&](const Rect& r) {
                return Rect{lcd->rect.x + r.x, lcd->rect.y + r.y, r.w, r.h};
            };
            if (layout_.lcd.analyzer.w > 0) {
                list.push_back({"analyseur", inside(layout_.lcd.analyzer)});
            }
            if (layout_.lcd.signal.w > 0) {
                list.push_back({"signal", inside(layout_.lcd.signal)});
            }
        }
        for (const radio3d::Element& e : layout_.elements) {
            if (e.kind == radio3d::Kind::LedBar) {
                list.push_back({e.id, e.rect});
            }
        }
        return list;
    }
    int spectrumRows() const override { return layout_.lcd.rows; }
    std::vector<Rect> dynamicRects() const override {
        std::vector<Rect> rects;
        for (const radio3d::Element& e : layout_.elements) {
            if (e.kind == radio3d::Kind::Network || e.kind == radio3d::Kind::StreamFlags) {
                rects.push_back(e.rect);
            }
        }
        return rects;
    }
    const Viewport& viewport() const override { return viewport_; }
    SceneFormat scene() const override { return layout_.format; }
    std::vector<std::string> notExported() const override {
        return {"texte de l'afficheur, du cadran et des légendes (écrits par l'interface 2D avec la police 5x7)",
                "numéros et genres de la graduation du cadran, indicateur réseau (texte)",
                "logo et liste des stations ou des pays des popups (contenu dynamique ; cadres exportés)",
                "rotation des boutons rotatifs entre deux crans",
                "parallaxe de la caméra (image fixe, caméra au repos)"};
    }

private:
    radio3d::FacadeLayout layout_;
    radio3d::RadioStyle style_;
    bool dirty_{false};
    Gpu gpu_;
    std::unique_ptr<radio3d::RadioRenderer> renderer_;
    Viewport viewport_;
};
#endif

#ifdef CDP_EXPORT_USB
// ---- Lecteur USB

const char* usbKindName(usbsurf::Kind kind) {
    using K = usbsurf::Kind;
    switch (kind) {
    case K::Plate: return "plaque";
    case K::Screw: return "vis";
    case K::KeyName: return "nom_cle";
    case K::Port: return "port";
    case K::Led: return "voyant";
    case K::Engraving: return "gravure";
    case K::ModeKey: return "touche_mode";
    case K::Key: return "touche";
    case K::Cover: return "pochette";
    case K::Lcd: return "afficheur";
    case K::Queue: return "file_attente";
    case K::VolumeValue: return "valeur_volume";
    }
    return "?";
}

class UsbDevice : public Device {
public:
    std::string id() const override { return "usb"; }

    bool prepare(const fs::path&, Finish finish, int, bool portrait, float aspect,
                 std::string& error) override {
        const std::string& builtIn = portrait ? usbsurf::builtInPortraitLayoutJson() : usbsurf::builtInLayoutJson();
        std::string source = portrait ? builtIn : cdpack::sharedText("appareils/usb/standard.json");
        if (source.empty()) {
            source = builtIn;
        }
        if (portrait) {
            source = withCdTab(source, false, 0).dump();
        }
        if (!usbsurf::parseFacadeLayout(source, layout_, error) &&
            !usbsurf::parseFacadeLayout(builtIn, layout_, error)) {
            return false;
        }
        layout_.fitTo(fitFormat(layout_.format, aspect));
        style_.finish = finish;
        style_.textureDir = kFinishTextureFolder;
        sequence_.configure(layout_.sequence);
        return true;
    }

    bool open(int width, int height, std::string& error) override {
        if (!gpu_.open(width, height, error)) {
            return false;
        }
        if (!rebuild(error)) {
            return false;
        }
        viewport_ = Viewport::fit(gpu_.width, gpu_.height, layout_.format);
        return true;
    }

    bool rebuild(std::string& error) {
        renderer_.reset();
        renderer_ = std::make_unique<usb3d::UsbRenderer>(layout_, style_);
        return renderer_->create(Quality::High, error);
    }

    void close() override {
        renderer_.reset();
        gpu_.window.destroy();
    }

    ImageData capture(const Spec& spec) override {
        cdpusb::UsbView view;
        view.power = spec.power;
        // Appareil sous tension : écran de lecture sans contenu (grille du spectre éteinte) ; les fenêtres
        // gardent leur contenu
        view.screen = spec.power ? cdpusb::Screen::Playing : cdpusb::Screen::Standby;
        view.volume = spec.volume;
        if (dirty_) {
            std::string error;
            rebuild(error);
            dirty_ = false;
        }
        dirty_ = spec.spectrum >= 0;
        if (spec.spectrum >= 0) {
            view.spectrum.assign(256, spec.spectrum);
        }
        renderer_->setBare(spec.popup < 0);
        if (spec.power) {
            for (const std::string& name : buttons()) {
                cdpusb::ButtonView button;
                button.pressed = name == spec.pressed;
                button.on = spec.allOn || name == spec.on;
                button.enabled = name != spec.disabled;
                view.buttons[name] = button;
            }
            if (spec.popup == 0) {
                view.screen = cdpusb::Screen::Bluetooth;
            } else if (spec.popup == 1) {
                view.screen = cdpusb::Screen::DecoderHelp;
            } else if (spec.popup == 2) {
                view.screen = cdpusb::Screen::SourceSelect;
            }
        }
        const Camera camera(packCamera(), layout_.format);
        renderer_->setKey(sequence_.restPose(false), view.keyName);
        renderer_->render(view, camera, viewport_, 100000);
        renderer_->render(view, camera, viewport_, 101000);
        return gpu_.grab();
    }

    std::vector<std::string> buttons() const override {
        std::vector<std::string> names;
        for (const usbsurf::Element* e : layout_.controls()) {
            if (!e->command.empty() && std::find(names.begin(), names.end(), e->command) == names.end()) {
                names.push_back(e->command);
            }
        }
        return names;
    }
    std::vector<std::string> popups() const override {
        return {"popup_bluetooth", "popup_decodeur", "popup_sources"};
    }

    json zones(const std::function<IRect(const Rect&)>& screen) const override {
        json list = json::array();
        for (const usbsurf::Element& e : layout_.elements) {
            if (e.kind == usbsurf::Kind::Screw || e.kind == usbsurf::Kind::Engraving) {
                continue;
            }
            list.push_back({{"id", e.id}, {"type", usbKindName(e.kind)}, {"commande", e.command},
                            {"rect", toJson(screen(e.rect))}});
        }
        json out = {{"elements_de_la_mise_en_page", list}};
        if (const usbsurf::Element* lcd = layout_.first(usbsurf::Kind::Lcd)) {
            // Afficheur à matrice de points : ordonnées relatives à la fenêtre, « point » : pas des points
            const usbsurf::LcdLayout& l = layout_.lcd;
            json lines = json::object();
            const auto line = [&](const char* name, const usbsurf::LcdLine& v) {
                lines[name] = {{"y", v.y}, {"point", v.dot}};
            };
            line("etat", l.state);
            line("texte", l.text);
            line("bas", l.bottom);
            if (l.rich) {
                line("artiste", l.artist);
                line("titre", l.title);
                line("album", l.album);
                line("tags", l.tags);
            }
            out["afficheur"] = {{"rect", toJson(screen(lcd->rect))},
                                {"echelle_scene", viewport_.scale},
                                {"marge", l.margin},
                                {"texte_gauche", l.textLeft},
                                {"couleur", {layout_.lcdColor.r * 255, layout_.lcdColor.g * 255, layout_.lcdColor.b * 255}},
                                {"lignes", lines}};
        }
        return out;
    }
    std::vector<CellRegion> cells() const override {
        if (const usbsurf::Element* lcd = layout_.first(usbsurf::Kind::Lcd)) {
            const Rect& zone = layout_.lcd.rich && layout_.lcd.spectrum.w > 0 ? layout_.lcd.spectrum : layout_.lcd.bottomZone;
            return {{"analyseur", {lcd->rect.x + zone.x, lcd->rect.y + zone.y, zone.w, zone.h}}};
        }
        return {};
    }
    int spectrumRows() const override { return layout_.lcd.rows; }
    std::vector<Rect> dynamicRects() const override {
        std::vector<Rect> rects;
        for (const usbsurf::Element& e : layout_.elements) {
            if (e.kind == usbsurf::Kind::Queue) {
                rects.push_back(e.rect);
            }
        }
        return rects;
    }
    const Viewport& viewport() const override { return viewport_; }
    SceneFormat scene() const override { return layout_.format; }
    std::vector<std::string> notExported() const override {
        return {"texte de l'afficheur, logo USB et pochette (dessinés par l'interface 2D ; cadres donnés)",
                "pochette et carrousel des pochettes (contenu dynamique)",
                "clé USB et son animation d'insertion et de retrait",
                "parallaxe de la caméra (image fixe, caméra au repos)"};
    }

private:
    usbsurf::FacadeLayout layout_;
    usb3d::UsbStyle style_;
    usbsurf::KeySequence sequence_;
    bool dirty_{false};
    Gpu gpu_;
    std::unique_ptr<usb3d::UsbRenderer> renderer_;
    Viewport viewport_;
};
#endif

std::unique_ptr<Device> makeDevice(const std::string& id) {
    if (id == "cd") {
        return std::make_unique<CdDevice>();
    }
#ifdef CDP_EXPORT_RADIO
    if (id == "tuner") {
        return std::make_unique<RadioDevice>();
    }
#endif
#ifdef CDP_EXPORT_USB
    if (id == "usb") {
        return std::make_unique<UsbDevice>();
    }
#endif
    return nullptr;
}

// ------------------------------------------------------------------ export d'une définition

// Médiane par canal de trois photos : une aiguille posée à trois endroits écartés ne masque jamais le
// fond que sur une des trois, la médiane redonne le fond sans aiguille
ImageData median3(const ImageData& a, const ImageData& b, const ImageData& c) {
    ImageData out = a;
    for (size_t i = 0; i < out.rgba.size(); ++i) {
        const uint8_t x = a.rgba[i], y = b.rgba[i], z = c.rgba[i];
        out.rgba[i] = std::max(std::min(x, y), std::min(std::max(x, y), z));
    }
    return out;
}

IRect clipTo(IRect r, int width, int height) {
    const int x0 = std::max(0, r.x), y0 = std::max(0, r.y);
    const int x1 = std::min(width, r.x + r.w), y1 = std::min(height, r.y + r.h);
    return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

// Plages consécutives où `marked` est vrai
std::vector<std::pair<int, int>> runsOf(const std::vector<bool>& marked, int origin) {
    std::vector<std::pair<int, int>> runs;
    int start = -1;
    for (int i = 0; i <= static_cast<int>(marked.size()); ++i) {
        const bool on = i < static_cast<int>(marked.size()) && marked[static_cast<size_t>(i)];
        if (on && start < 0) {
            start = i;
        } else if (!on && start >= 0) {
            runs.push_back({origin + start, i - start});
            start = -1;
        }
    }
    return runs;
}

struct Output {
    fs::path dir;
    Definition definition;
    double factor;          // pixels de cette définition par pixel de la référence
    ImageData rest;         // fond
    ImageData powered;      // appareil sous tension
    ImageData bare;         // idem sans aiguilles (médiane de trois positions)
    std::vector<std::pair<std::string, IRect>> verifyPieces;   // pièces d'animation à poser pour la vérification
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

struct Options {
    fs::path ui, out;
    bool verify{false}, debug{false};
};

// Une exécution : un appareil, une façade, une finition, une orientation et un rapport, avec la
// définition de référence puis celles qui en sont déduites. Retourne le nombre d'échecs ; -1 : ignorée.
int exportRun(const Options& options, const std::string& deviceId, int facade, const std::string& finishName,
              Finish finish, bool portrait, const std::string& aspectName,
              const std::vector<Definition>& run, int& files) {
    std::unique_ptr<Device> device = makeDevice(deviceId);
    if (!device) {
        return 0;
    }
    const Definition& reference = run.front();
    std::string error;
    if (!device->prepare(options.ui, finish, facade, portrait,
                         static_cast<float>(reference.width) / static_cast<float>(reference.height), error)) {
        std::fprintf(stderr, "IGNORÉ %s %s %s : %s\n", deviceId.c_str(), portrait ? "portrait" : "paysage",
                     aspectName.c_str(), error.c_str());
        return -2;
    }
    if (!device->open(reference.width, reference.height, error)) {
        std::fprintf(stderr, "IGNORÉ %s %s %s %s : %s\n", deviceId.c_str(), finishName.c_str(),
                     aspectName.c_str(), reference.name.c_str(), error.c_str());
        device->close();
        return -1;
    }

    const std::string deviceDir = deviceId + (device->facades().size() > 1 ? "_f" + std::to_string(facade) : "");
    const std::string label = std::string(portrait ? "portrait" : "paysage") + "_" + aspectName;
    std::vector<Output> outputs;
    for (const Definition& d : run) {
        Output o;
        o.definition = d;
        o.factor = static_cast<double>(d.width) / reference.width;
        o.dir = options.out / deviceDir / finishName / label / d.name;
        outputs.push_back(std::move(o));
    }
    const auto each = [&](const ImageData& frame, const auto& action) {
        for (Output& o : outputs) {
            action(o, scaleTo(frame, o.definition.width, o.definition.height));
        }
    };
    const auto scaledAll = [&](const ImageData& frame) {
        std::vector<ImageData> frames;
        for (const Output& o : outputs) {
            frames.push_back(scaleTo(frame, o.definition.width, o.definition.height));
        }
        return frames;
    };

    // Photo d'un état : les afficheurs reprennent le fond éteint (leur contenu est dessiné par
    // l'interface 2D, pas par ces images). Les fenêtres, qui les recouvrent, ne sont pas masquées.
    Spec restSpec;
    const ImageData restReference = device->capture(restSpec);
    const std::vector<Rect> dynamic = device->dynamicRects();
    const auto shoot = [&](const Spec& spec, bool mask = true) {
        ImageData frame = device->capture(spec);
        if (mask && spec.power) {
            for (const Rect& r : dynamic) {
                const IRect box = scaled(r, device->viewport(), 1.0);
                for (int y = std::max(0, box.y); y < std::min(frame.height, box.y + box.h); ++y) {
                    const int x0 = std::max(0, box.x), x1 = std::min(frame.width, box.x + box.w);
                    if (x1 > x0) {
                        std::copy(restReference.at(x0, y), restReference.at(x0, y) + (x1 - x0) * 4, frame.at(x0, y));
                    }
                }
            }
        }
        return frame;
    };

    // Fond : appareil éteint ; puis appareil sous tension
    Spec poweredSpec;
    poweredSpec.power = true;
    if (options.debug) {
        // Le rendu est-il reproductible ? Deux photos du même état doivent être identiques
        const ImageData first = device->capture(poweredSpec);
        const ImageData second = device->capture(poweredSpec);
        const IRect box = differenceBox(first, second, {0, 0, first.width, first.height});
        std::fprintf(stderr, "reproductibilité : zone %d,%d %dx%d\n", box.x, box.y, box.w, box.h);
    }
    each(restReference, [&](Output& o, const ImageData& frame) {
        o.rest = frame;
        o.write("fond", frame);
    });
    const std::vector<NeedleRegion> needles = device->needles();
    {
        const std::vector<ImageData> defaults = scaledAll(shoot(poweredSpec));
        std::vector<ImageData> bares = defaults;
        if (!needles.empty()) {
            // Trois positions très écartées pour toutes les aiguilles : la médiane est le fond nu
            Spec a = poweredSpec, b = poweredSpec, c = poweredSpec;
            a.vuLeft = a.vuRight = -20;
            a.dial = 0.1;
            b.vuLeft = b.vuRight = -8;
            b.dial = 0.5;
            c.vuLeft = c.vuRight = 3;
            c.dial = 0.9;
            const ImageData fa = shoot(a), fb = shoot(b), fc = shoot(c);
            bares = scaledAll(median3(fa, fb, fc));
        }
        for (size_t k = 0; k < outputs.size(); ++k) {
            Output& o = outputs[k];
            o.powered = defaults[k];
            o.bare = bares[k];
            const IRect box = differenceBox(o.bare, o.rest, {0, 0, o.bare.width, o.bare.height});
            if (!box.empty()) {
                o.write("allume", crop(o.bare, box));
                o.boxes["allume"] = box;
            }
        }
    }

    // Touches : éteinte (= appareil sous tension), allumée, enfoncée, désactivée
    for (const std::string& name : device->buttons()) {
        struct Variant { const char* suffix; Spec spec; };
        std::vector<Variant> variants(3, Variant{"", poweredSpec});
        variants[0] = {"on", poweredSpec};
        variants[0].spec.on = name;
        variants[1] = {"enfonce", poweredSpec};
        variants[1].spec.pressed = name;
        variants[2] = {"desactive", poweredSpec};
        variants[2].spec.disabled = name;
        std::vector<std::vector<ImageData>> perOutput(outputs.size());
        for (const Variant& v : variants) {
            const std::vector<ImageData> frames = scaledAll(shoot(v.spec));
            for (size_t k = 0; k < outputs.size(); ++k) {
                perOutput[k].push_back(frames[k]);
            }
        }
        for (size_t k = 0; k < outputs.size(); ++k) {
            Output& o = outputs[k];
            IRect box;
            for (size_t v = 0; v < variants.size(); ++v) {
                const ImageData& frame = perOutput[k][v];
                const IRect own = differenceBox(frame, o.powered, {0, 0, frame.width, frame.height});
                if (options.debug) {
                    std::fprintf(stderr, "  %s_%s : zone %d,%d %dx%d\n", name.c_str(), variants[v].suffix,
                                 own.x, own.y, own.w, own.h);
                }
                box = unite(box, own);
            }
            if (box.empty()) {
                std::fprintf(stderr, "avertissement : la touche %s ne change pas d'aspect (%s)\n",
                             name.c_str(), o.definition.name.c_str());
                continue;
            }
            std::string safe = name;
            std::replace(safe.begin(), safe.end(), ':', '_');
            json states = json::object();
            o.write(safe + "_eteint", crop(o.powered, box));
            states["eteint"] = safe + "_eteint.png";
            for (size_t v = 0; v < variants.size(); ++v) {
                o.write(safe + "_" + variants[v].suffix, crop(perOutput[k][v], box));
                states[variants[v].suffix] = safe + "_" + variants[v].suffix + ".png";
            }
            o.boxes[name] = box;
            o.elements.push_back({{"nom", name}, {"fichier_base", safe}, {"type", "touche"},
                                  {"rect", toJson(box)}, {"etats", states}});
        }
    }

    // Volume : la poignée à plusieurs positions (curseur ou bouton rotatif)
    {
        const int steps[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
        std::vector<std::vector<ImageData>> perOutput(outputs.size());
        for (const int volume : steps) {
            Spec spec = poweredSpec;
            spec.volume = volume;
            const std::vector<ImageData> frames = scaledAll(shoot(spec));
            for (size_t k = 0; k < outputs.size(); ++k) {
                perOutput[k].push_back(frames[k]);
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
            o.elements.push_back({{"nom", "volume"}, {"type", "volume"}, {"rect", toJson(box)},
                                  {"positions", positions}});
        }
    }

    // Aiguilles : une image par valeur, limitée à ce qui change dans la zone de l'aiguille
    for (const NeedleRegion& needle : needles) {
        std::vector<double> values;
        if (needle.vu) {
            for (int db = -20; db <= 3; ++db) {
                values.push_back(db);
            }
        } else {
            for (int i = 0; i <= 20; ++i) {
                values.push_back(i / 20.0);
            }
        }
        std::vector<json> lists(outputs.size(), json::array());
        for (size_t v = 0; v < values.size(); ++v) {
            Spec spec = poweredSpec;
            if (needle.vu) {
                (needle.right ? spec.vuRight : spec.vuLeft) = values[v];
            } else {
                spec.dial = values[v];
            }
            const std::vector<ImageData> frames = scaledAll(shoot(spec));
            for (size_t k = 0; k < outputs.size(); ++k) {
                Output& o = outputs[k];
                Rect room = needle.rect;
                room.x -= 6;
                room.y -= 6;
                room.w += 12;
                room.h += 12;
                const IRect region =
                    clipTo(scaled(room, device->viewport(), o.factor), frames[k].width, frames[k].height);
                const IRect box = differenceBox(frames[k], o.bare, region);
                if (box.empty()) {
                    continue;
                }
                char name[96];
                std::snprintf(name, sizeof(name), "%s_%02zu", needle.name.c_str(), v);
                o.write(name, crop(frames[k], box));
                lists[k].push_back({{"valeur", values[v]}, {"fichier", std::string(name) + ".png"}, {"rect", toJson(box)}});
                if ((needle.vu && values[v] == -8) || (!needle.vu && values[v] == 0.5)) {
                    o.verifyPieces.push_back({std::string(name) + ".png", box});
                }
            }
        }
        for (size_t k = 0; k < outputs.size(); ++k) {
            outputs[k].elements.push_back({{"nom", needle.name},
                                           {"type", needle.vu ? "vumetre" : "cadran"},
                                           {"unite", needle.vu ? "dB" : "position"},
                                           {"images", lists[k]}});
        }
    }

    // Cellules (spectre, barre de voyants, barres du signal) : une image « tout allumé » par zone et la
    // position de chaque cellule ; le fond (bare) montre toutes les cellules éteintes
    const std::vector<CellRegion> cellRegions = device->cells();
    if (!cellRegions.empty()) {
        Spec lit = poweredSpec;
        lit.quality = 1;
        lit.spectrum = device->spectrumRows();
        const std::vector<ImageData> frames = scaledAll(shoot(lit));
        for (size_t k = 0; k < outputs.size(); ++k) {
            Output& o = outputs[k];
            for (const CellRegion& cell : cellRegions) {
                Rect room = cell.rect;
                room.x -= 3;
                room.y -= 3;
                room.w += 6;
                room.h += 6;
                const IRect region =
                    clipTo(scaled(room, device->viewport(), o.factor), frames[k].width, frames[k].height);
                const IRect box = differenceBox(frames[k], o.bare, region);
                if (box.empty()) {
                    continue;
                }
                // Cœur des cellules : écart marqué avec le fond éteint (hors halo)
                const auto marked = [&](int x, int y) {
                    int worst = 0;
                    for (int c = 0; c < 3; ++c) {
                        worst = std::max(worst, std::abs(static_cast<int>(frames[k].at(x, y)[c]) -
                                                         static_cast<int>(o.bare.at(x, y)[c])));
                    }
                    return worst > 40;
                };
                std::vector<bool> columnHit(static_cast<size_t>(box.w), false);
                for (int x = 0; x < box.w; ++x) {
                    for (int y = 0; y < box.h && !columnHit[static_cast<size_t>(x)]; ++y) {
                        columnHit[static_cast<size_t>(x)] = marked(box.x + x, box.y + y);
                    }
                }
                json columns = json::array();
                const auto xr = runsOf(columnHit, box.x);
                for (size_t c = 0; c < xr.size(); ++c) {
                    // Limites des colonnes : à mi-chemin des colonnes voisines
                    const int left = c == 0 ? box.x : (xr[c - 1].first + xr[c - 1].second + xr[c].first) / 2;
                    const int right = c + 1 == xr.size() ? box.x + box.w
                                                         : (xr[c].first + xr[c].second + xr[c + 1].first) / 2;
                    std::vector<bool> rowHit(static_cast<size_t>(box.h), false);
                    for (int y = 0; y < box.h; ++y) {
                        for (int x = xr[c].first; x < xr[c].first + xr[c].second && !rowHit[static_cast<size_t>(y)]; ++x) {
                            rowHit[static_cast<size_t>(y)] = marked(x, box.y + y);
                        }
                    }
                    const auto yr = runsOf(rowHit, box.y);
                    json cellsOfColumn = json::array();
                    for (size_t r = 0; r < yr.size(); ++r) {
                        const int top = r == 0 ? std::max(box.y, yr[r].first - 2)
                                               : (yr[r - 1].first + yr[r - 1].second + yr[r].first) / 2;
                        const int bottom = r + 1 == yr.size()
                                               ? std::min(box.y + box.h, yr[r].first + yr[r].second + 2)
                                               : (yr[r].first + yr[r].second + yr[r + 1].first) / 2;
                        cellsOfColumn.push_back({{"y", top}, {"h", bottom - top}});
                    }
                    columns.push_back({{"x", left}, {"w", right - left}, {"cellules", cellsOfColumn}});
                }
                const std::string name = cell.name + "_allume";
                o.write(name, crop(frames[k], box));
                o.verifyPieces.push_back({name + ".png", box});
                o.elements.push_back({{"nom", cell.name}, {"type", "cellules"}, {"rect", toJson(box)},
                                      {"image_allumee", name + ".png"}, {"colonnes", columns}});
            }
        }
    }

    // Fenêtres : la façade avec chacune ouverte, comparée à l'appareil sous tension non masqué
    const std::vector<std::string> popupNames = device->popups();
    const std::vector<ImageData> rawPowered = scaledAll(device->capture(poweredSpec));
    for (size_t p = 0; p < popupNames.size(); ++p) {
        Spec spec = poweredSpec;
        spec.popup = static_cast<int>(p);
        const std::vector<ImageData> frames = scaledAll(device->capture(spec));
        for (size_t k = 0; k < outputs.size(); ++k) {
            Output& o = outputs[k];
            const IRect box = differenceBox(frames[k], rawPowered[k], {0, 0, frames[k].width, frames[k].height});
            if (box.empty()) {
                continue;
            }
            o.write(popupNames[p], crop(frames[k], box));
            o.boxes[popupNames[p]] = box;
            o.elements.push_back({{"nom", popupNames[p]}, {"type", "popup"}, {"rect", toJson(box)},
                                  {"fichier", popupNames[p] + ".png"}});
        }
    }

    // Autres états (tiroir du lecteur de CD) : comparés à l'appareil sous tension, tiroir fermé
    for (const auto& [stateName, stateSpec] : device->stateFrames()) {
        const std::vector<ImageData> frames = scaledAll(device->capture(stateSpec));
        for (size_t k = 0; k < outputs.size(); ++k) {
            Output& o = outputs[k];
            const IRect box = differenceBox(frames[k], rawPowered[k], {0, 0, frames[k].width, frames[k].height});
            if (box.empty()) {
                continue;
            }
            o.write(stateName, crop(frames[k], box));
            o.boxes[stateName] = box;
            o.elements.push_back({{"nom", stateName}, {"type", "etat"}, {"rect", toJson(box)},
                                  {"fichier", stateName + ".png"}});
        }
    }

    // Vérification : tout allumé d'un coup, recomposé depuis les fichiers écrits
    ImageData allOn;
    if (options.verify) {
        Spec spec = poweredSpec;
        spec.allOn = true;
        spec.volume = 100;
        spec.vuLeft = spec.vuRight = -8;
        spec.dial = 0.5;
        spec.quality = 1;
        spec.spectrum = device->spectrumRows() > 0 ? device->spectrumRows() : -1;
        allOn = shoot(spec);
    }

    int failures = 0;
    for (Output& o : outputs) {
        const auto toScreen = [&](const Rect& r) { return scaled(r, device->viewport(), o.factor); };
        json notExported = json::array();
        for (const std::string& item : device->notExported()) {
            notExported.push_back(item);
        }
        json description = {
            {"version", 1},
            {"appareil", deviceId},
            {"facade", facade},
            {"format", portrait ? "portrait" : "standard"},
            {"orientation", portrait ? "portrait" : "paysage"},
            {"finition", finishName},
            {"rapport", aspectName},
            {"definition", {{"nom", o.definition.name}, {"largeur", o.definition.width},
                            {"hauteur", o.definition.height}, {"rendue_directement", o.definition.native}}},
            {"scene", {{"largeur", device->scene().width}, {"hauteur", device->scene().height}}},
            {"echelle", device->viewport().scale * o.factor},
            {"fond", "fond.png"},
            {"sous_tension", {{"fichier", "allume.png"}, {"rect", o.boxes.count("allume") ? toJson(o.boxes["allume"]) : json()}}},
            {"zones", device->zones(toScreen)},
            {"elements", o.elements},
            {"non_exporte", notExported},
        };
        {
            std::ofstream file(o.dir / "description.json", std::ios::binary);
            file << description.dump(2) << "\n";
        }
        files += o.written + 1;
        std::printf("%s f%d %s %s %s/%s : %d images\n", deviceId.c_str(), facade, finishName.c_str(),
                    portrait ? "portrait" : "paysage", aspectName.c_str(), o.definition.name.c_str(), o.written);

        if (options.verify) {
            // Recompose : fond, mise sous tension, puis chaque touche allumée et le volume au maximum
            ImageData composed;
            ImageData piece;
            const bool loaded = readPng(o.dir / "fond.png", composed);
            if (loaded && o.boxes.count("allume") && readPng(o.dir / "allume.png", piece)) {
                paste(composed, piece, o.boxes["allume"].x, o.boxes["allume"].y);
            }
            for (const json& element : o.elements) {
                if (element["type"] != "touche") {
                    continue;
                }
                const std::string name = element["nom"];
                const std::string base = element["fichier_base"];
                if (readPng(o.dir / (base + "_on.png"), piece)) {
                    paste(composed, piece, o.boxes[name].x, o.boxes[name].y);
                }
            }
            if (o.boxes.count("volume") && readPng(o.dir / "volume_100.png", piece)) {
                paste(composed, piece, o.boxes["volume"].x, o.boxes["volume"].y);
            }
            for (const auto& [fileName, box] : o.verifyPieces) {
                if (readPng(o.dir / fileName, piece)) {
                    paste(composed, piece, box.x, box.y);
                }
            }
            const ImageData expected = scaleTo(allOn, o.definition.width, o.definition.height);
            const double difference = meanDifference(composed, expected);
            if (options.debug) {
                ImageData delta;
                delta.resize(expected.width, expected.height);
                for (size_t i = 0; i < delta.rgba.size(); ++i) {
                    const int d = std::abs(static_cast<int>(composed.rgba[i]) - static_cast<int>(expected.rgba[i]));
                    delta.rgba[i] = i % 4 == 3 ? 255 : static_cast<uint8_t>(std::min(255, d * 8));
                }
                writePng(o.dir / "_ecart.png", delta);
                writePng(o.dir / "_recompose.png", composed);
                writePng(o.dir / "_attendu.png", expected);
            }
            std::printf("  vérification : écart moyen %.4f / 255\n", difference);
            if (!loaded || difference < 0 || difference > 0.25) {
                std::fprintf(stderr, "ÉCHEC de la vérification (%s %s %s %s)\n", deviceId.c_str(),
                             finishName.c_str(), aspectName.c_str(), o.definition.name.c_str());
                ++failures;
            }
        }
        if (!o.ok) {
            ++failures;
        }
    }
    device->close();
    return failures;
}

} // namespace

// ------------------------------------------------------------------ programme

int main(int argc, char** argv) {
    Options options;
    std::vector<std::string> deviceNames = {"cd", "tuner", "usb"};
    std::vector<int> facadeFilter = {1, 2, 3};
    std::vector<std::string> finishes = {"champagne"};
    std::vector<std::string> orientations = {"paysage", "portrait"};
    std::vector<std::string> aspectNames = {"16x9", "4x3"};
    std::vector<std::string> definitionNames = {"4k", "2k5", "fhd", "petit"};
    bool list = false;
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
            options.ui = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--sortie" && more) {
            options.out = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--appareil" && more) {
            deviceNames = split(argv[++i]);
        } else if (arg == "--facade" && more) {
            facadeFilter.clear();
            for (const std::string& f : split(argv[++i])) {
                facadeFilter.push_back(std::atoi(f.c_str()));
            }
        } else if (arg == "--finition" && more) {
            const std::string value = argv[++i];
            finishes = value == "toutes" ? std::vector<std::string>{"champagne", "argent", "noir", "acajou"}
                                         : split(value);
        } else if (arg == "--orientation" && more) {
            orientations = split(argv[++i]);
        } else if (arg == "--rapport" && more) {
            aspectNames = split(argv[++i]);
        } else if (arg == "--definition" && more) {
            definitionNames = split(argv[++i]);
        } else if (arg == "--verifier") {
            options.verify = true;
        } else if (arg == "--debug") {
            options.debug = true;
        } else if (arg == "--liste") {
            list = true;
        } else {
            std::fprintf(stderr,
                         "usage : export_2d --ui <dossier ui/> --sortie <dossier> [--appareil cd,tuner,usb] "
                         "[--facade 1,2,3] [--finition champagne,argent,noir,acajou|toutes] "
                         "[--orientation paysage,portrait] [--rapport 16x9,4x3] [--definition "
                         "4k,2k5,fhd,petit] [--verifier] [--liste]\n");
            return 2;
        }
    }
    if (list) {
        for (const std::string& name : deviceNames) {
            if (std::unique_ptr<Device> device = makeDevice(name)) {
                std::printf("%s : éléments non exportés (à dessiner par l'interface 2D)\n", name.c_str());
                for (const std::string& item : device->notExported()) {
                    std::printf("  - %s\n", item.c_str());
                }
            }
        }
        return 0;
    }
    if (options.ui.empty() || options.out.empty()) {
        std::fprintf(stderr, "--ui et --sortie sont obligatoires\n");
        return 2;
    }

    // Le pack d'interface est lu dans le dossier source (service partagé)
#ifdef _WIN32
    _putenv_s("CDPLAT_IN3D_UI_SOURCE", cdp::pathToUtf8(options.ui).c_str());
#else
    setenv("CDPLAT_IN3D_UI_SOURCE", cdp::pathToUtf8(options.ui).c_str(), 1);
#endif

    int failures = 0, files = 0, skipped = 0, unavailable = 0;
    for (const std::string& deviceName : deviceNames) {
        const std::unique_ptr<Device> probe = makeDevice(deviceName);
        if (!probe) {
            std::fprintf(stderr, "appareil inconnu ou non construit : %s\n", deviceName.c_str());
            return 2;
        }
        for (const int facade : probe->facades()) {
            if (std::find(facadeFilter.begin(), facadeFilter.end(), facade) == facadeFilter.end()) {
                continue;
            }
            for (const std::string& finishName : finishes) {
                Finish finish = Finish::Champagne;
                if (!parseFinish(finishName, finish)) {
                    std::fprintf(stderr, "finition inconnue : %s\n", finishName.c_str());
                    return 2;
                }
                for (const std::string& orientation : orientations) {
                    const bool portrait = orientation == "portrait";
                    for (const std::string& aspectName : aspectNames) {
                        // Une exécution par taille rendue : la référence (les autres en sont déduites),
                        // puis chaque taille rendue directement
                        std::vector<std::vector<Definition>> runs;
                        std::vector<Definition> reduced;
                        for (const Definition& d : definitionsFor(aspectName, portrait)) {
                            if (std::find(definitionNames.begin(), definitionNames.end(), d.name) ==
                                definitionNames.end()) {
                                continue;
                            }
                            if (d.native) {
                                runs.push_back({d});
                            } else {
                                reduced.push_back(d);
                            }
                        }
                        if (!reduced.empty()) {
                            runs.insert(runs.begin(), reduced);   // la plus grande (première) sert de référence
                        }
                        for (const std::vector<Definition>& run : runs) {
                            const int result = exportRun(options, deviceName, facade, finishName, finish,
                                                         portrait, aspectName, run, files);
                            if (result == -1) {
                                ++skipped;
                            } else if (result == -2) {
                                ++unavailable;
                            } else {
                                failures += result;
                            }
                        }
                    }
                }
            }
        }
    }
    GlWindow::quit();
    std::printf("%d fichiers, %d échec(s), %d variante(s) sans mise en page\n", files, failures, unavailable);
    if (files == 0 && skipped > 0) {
        return 77;   // aucun contexte OpenGL ES 2.0 : test ignoré
    }
    return failures == 0 ? 0 : 1;
}
