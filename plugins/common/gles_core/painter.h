#pragma once

// Matières et primitives de dessin des façades : métal de la finition, touches
// gravées, aplats, textes, vitres, ombres et voyants. Un contexte GL ES 2.0 doit
// être courant

#include "geometry.h"
#include "gfx.h"
#include "finish.h"
#include "quality.h"
#include "surface.h"
#include "texgen.h"

#include <glm/glm.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>
#include <vector>

namespace cdp3d {

struct PainterStyle {
    Finish finish{Finish::Champagne};
    std::string textureDir;     // dossier des textures dans le pack ; vide : teinte unie
    float finishTile{1024.0f};
};

// Texte ou dessin rasterisé, retraité seulement quand sa clé change
struct Label {
    Surface surface;
    Texture texture;
    std::string key;

    // true : à redessiner dans la surface, vidée ; appeler ensuite commit()
    bool begin(const std::string& newKey, float width, float height, float scale);
    void commit() { texture.upload(surface); }
};

// Apparence d'une touche gravée (shader des boutons)
struct KeyPaint {
    glm::vec2 size{1};          // en unités
    int icon{-1};               // case de l'atlas ; -1 : aucune
    glm::vec2 iconCenter{0.5f, 0.5f};   // sur la face, en uv
    float iconSize{0};          // côté de la case, en unités
    glm::vec3 ledOn{1};
    glm::vec3 ledOff{0};
    float led{0};
    float enabled{1};
    float press{0};
    float ring{0};              // progression d'un appui long
    bool concentric{true};
    glm::vec3 color{0.5f};
    float roughness{0.30f};
    float sheen{0.45f};
};

class Painter {
public:
    // `icons` : atlas des gravures, `iconColumns` x `iconRows` cases.
    // `occlusion` : ombres propres à la façade (facadeOcclusion)
    bool create(Quality quality, const PainterStyle& style, const ImageData& icons,
                int iconColumns, int iconRows, const ImageData& occlusion,
                const std::string& vertexDefines, std::string& error);
    void destroy();
    bool mapped() const { return mapped_; }
    const std::string& warning() const { return warning_; }
    Quality quality() const { return quality_; }
    const FinishStyle& finishColors() const { return finishColors_; }
    TrueTypeFont& font() { return font_; }
    FrameStats& stats() { return stats_; }

    // Début d'image : caméra, rotation du boîtier et assombrissement
    void begin(const glm::mat4& viewProjection, const glm::vec3& eye, const glm::mat4& rotation,
               float dim, float pixelScale);
    void setDim(float dim) { dim_ = dim; }
    float pixelScale() const { return pixelScale_; }

    // Couleur d'une surface de la finition ; `tone` 0,93 : la plaque
    glm::vec3 surfaceColor(float tone) const;
    // Teinte unie de la finition, pour les pièces sans texture (touches, boutons)
    glm::vec3 finishTint(float tone) const;
    // Solide chanfreiné mis en cache par dimensions
    const Mesh& plate(float width, float height, float radius, float bevel, float top,
                      float bottom);

    // Métal ; `finished` : texture de la finition, `color` devenant un gain
    void metal(const Mesh& mesh, const glm::mat4& model, glm::vec3 color, bool finished,
               float roughness = 0.35f, float brushStrength = 0.6f, float occlusion = 0.0f,
               float sheen = 0.5f, bool concentric = false, float opacity = 1.0f);
    void key(const Mesh& mesh, const glm::mat4& model, const KeyPaint& paint);
    void matte(const Mesh& mesh, const glm::mat4& model, glm::vec3 color, float opacity = 1);

    // Aplat et image sur un rectangle de la mise en page à la hauteur z
    void solid(const Rect& r, float z, glm::vec4 color, float opacity = 1,
               const glm::mat4& base = glm::mat4(1));
    void image(const Rect& r, float z, const Texture& texture, float opacity = 1,
               bool halo = false, const glm::mat4& base = glm::mat4(1),
               glm::vec4 tint = glm::vec4(1));
    // Quadrilatère unité transformé (aiguilles, repères)
    void quadMesh(const glm::mat4& model, glm::vec4 color, float opacity = 1);
    // Halo circulaire lumineux (anneau autour d'un bouton rond qui le recouvre au centre)
    void halo(Point center, float z, float radius, glm::vec3 color, float opacity,
              const glm::mat4& base = glm::mat4(1));
    // Ombre douce autour d'un rectangle
    void shadow(const Rect& r, float z, float opacity, const glm::mat4& base = glm::mat4(1));
    // Disque lumineux avec halo en qualité moyenne et haute
    void led(Point center, float z, float radius, glm::vec3 color, float intensity,
             const glm::mat4& base = glm::mat4(1));
    void glass(const Rect& r, float z, const glm::vec3& cameraEye, float opacity = 1,
               const glm::mat4& base = glm::mat4(1));
    // Analyseur en dégradé : `mesh` vient de equalizerMesh
    void equalizer(const Mesh& mesh, const glm::mat4& model, const std::vector<float>& levels,
                   int columns, int rows, glm::vec3 color, float opacity = 1);

    size_t gpuBytes() const;

private:
    static float sheenScale() { return currentFormat().width == kStandardFormat.width ? 1.0f : 0.0f; }
    void useMetal(Program& program, const Texture& brush, float opacity);

    Quality quality_{Quality::Low};
    PainterStyle style_;
    FinishStyle finishColors_{finishStyle(Finish::Champagne)};
    bool mapped_{false};
    std::string warning_;
    glm::vec3 finishAverage_{0};
    TrueTypeFont font_;
    int iconColumns_{1};
    int iconRows_{1};

    Program metal_, key_, textured_, halo_, equalizer_, glass_, matte_;
    Texture brush_, brushRound_, matcap_, occlusion_, icons_, white_, shadow_, glow_;
    std::vector<unsigned char> fontData_;   // octets de la police : doivent vivre autant qu'elle
    Texture finishSurface_, finishNormals_;
    Mesh unitQuad_;
    std::map<std::string, std::unique_ptr<Mesh>> plates_;

    glm::mat4 viewProjection_{1};
    glm::mat4 rotation_{1};
    glm::vec3 eye_{0};
    float dim_{0};
    float pixelScale_{1};
    FrameStats stats_;
};

// Transformation d'un rectangle de la mise en page : quadrilatère unité -> monde
glm::mat4 placeRect(const glm::mat4& base, const Rect& r, float z);
// Centre d'un point de la mise en page à la hauteur z, en coordonnées monde
glm::vec3 worldPoint(Point layout, float z);

} // namespace cdp3d
