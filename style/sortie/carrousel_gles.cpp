#include "carrousel_gles.h"

#include "style/surface/text.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengles2.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace cdpstyle {
namespace {

#define GL_FUNCTIONS(X)                                                                              \
    X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource)                \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv)                \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) X(PFNGLATTACHSHADERPROC, glAttachShader)              \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) X(PFNGLLINKPROGRAMPROC, glLinkProgram)      \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLUSEPROGRAMPROC, glUseProgram)                    \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) X(PFNGLUNIFORM1FPROC, glUniform1f)          \
    X(PFNGLUNIFORM4FPROC, glUniform4f) X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)        \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)                                   \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays) X(PFNGLGENTEXTURESPROC, glGenTextures)                      \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) X(PFNGLTEXIMAGE2DPROC, glTexImage2D)                      \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) X(PFNGLDELETETEXTURESPROC, glDeleteTextures)          \
    X(PFNGLENABLEPROC, glEnable) X(PFNGLBLENDFUNCPROC, glBlendFunc)                                  \
    X(PFNGLCLEARCOLORPROC, glClearColor) X(PFNGLCLEARPROC, glClear) X(PFNGLVIEWPORTPROC, glViewport)

struct Texture {
    GLuint id{0};
    std::shared_ptr<const std::vector<uint8_t>> pixels;   // gardés : leur adresse sert de clé
};

} // namespace

struct CarouselGles::Impl {
#define DECLARE(type, name) type name = nullptr;
    GL_FUNCTIONS(DECLARE)
#undef DECLARE

    const Style* style{nullptr};
    SDL_Window* window{nullptr};
    bool borrowed{false};     // fenêtre de l'application : rendue, jamais détruite
    SDL_GLContext context{nullptr};
    int rotation{0};
    CarouselLayout layout;
    GLint light{-1}, turn{-1};
    std::map<const uint8_t*, Texture> textures;
    GLuint blank{0}, strip{0};
    std::string caption;            // contenu du bandeau en place
    float shown{-1};                // position affichée, qui rejoint celle de l'appareil
    int target{-1};
    size_t art{0};                  // pochettes présentes au dernier dessin
    std::chrono::steady_clock::time_point last{};

    GLuint upload(const uint8_t* pixels, int width, int height) {
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return id;
    }

    bool program(std::string& error) {
        const auto compile = [this](GLenum type, const char* source) {
            const GLuint s = glCreateShader(type);
            glShaderSource(s, 1, &source, nullptr);
            glCompileShader(s);
            return s;
        };
        const GLuint p = glCreateProgram();
        glAttachShader(p, compile(GL_VERTEX_SHADER,
            "attribute vec4 p; attribute vec3 t; uniform vec4 turn; varying vec2 uv; varying float a;\n"
            "void main() { gl_Position = vec4(dot(turn.xy, p.xy), dot(turn.zw, p.xy), 0.0, p.w);\n"
            "uv = t.xy; a = t.z; }"));
        glAttachShader(p, compile(GL_FRAGMENT_SHADER,
            "precision mediump float; varying vec2 uv; varying float a; uniform sampler2D s;\n"
            "uniform float light;\n"
            "void main() { vec4 c = texture2D(s, uv); gl_FragColor = vec4(c.rgb * light, c.a * a); }"));
        glBindAttribLocation(p, 0, "p");
        glBindAttribLocation(p, 1, "t");
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            error = "programme OpenGL ES refusé";
            return false;
        }
        glUseProgram(p);
        light = glGetUniformLocation(p, "light");
        turn = glGetUniformLocation(p, "turn");
        return true;
    }

    // Quadrilatère : coins en unités d'écran depuis le milieu (y vers le haut) et profondeur
    void quad(const float (&corner)[4][3], const float (&uv)[4][3]) {
        float p[4][4];
        const float eye = layout.unit * 3.2f;
        for (int v = 0; v < 4; ++v) {
            p[v][0] = corner[v][0] / (layout.width / 2);
            p[v][1] = corner[v][1] / (layout.height / 2);
            p[v][2] = 0;
            p[v][3] = (eye + corner[v][2]) / eye;
        }
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, p);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, uv);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void cover(float offset, GLuint texture) {
        const float turned = std::clamp(offset, -1.0f, 1.0f);
        const float angle = -turned * 1.05f;                    // les voisines se tournent
        const float c = std::cos(angle), s = std::sin(angle), half = layout.unit / 2;
        const float x = layout.x(offset), depth = std::fabs(turned) * layout.unit * 0.55f;
        const float y = layout.height / 2 - layout.centerY;
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1f(light, 1.0f - 0.45f * std::fabs(turned));
        for (const bool mirror : {false, true}) {
            float corner[4][3], uv[4][3];
            for (int v = 0; v < 4; ++v) {
                const float side = v & 1 ? half : -half;
                const bool top = v < 2;
                corner[v][0] = x + side * c;
                corner[v][1] = y + (mirror ? (top ? -half - 4 : -half - 4 - layout.unit * 0.6f)
                                           : (top ? half : -half));
                corner[v][2] = depth + side * s;
                uv[v][0] = v & 1 ? 1.0f : 0.0f;
                uv[v][1] = mirror ? (top ? 1.0f : 0.4f) : (top ? 0.0f : 1.0f);
                uv[v][2] = mirror ? (top ? 0.35f : 0.0f) : 1.0f;
            }
            quad(corner, uv);
        }
    }

    // Album, artiste, rang et « fermer », dessinés comme le reste puis posés en une image
    void drawStrip(const Window& content, const std::string& closeText) {
        const bool chosen = content.selected >= 0 && content.selected < static_cast<int>(content.items.size());
        const std::string album = chosen ? content.items[static_cast<size_t>(content.selected)].text : std::string();
        const std::string artist = chosen ? content.items[static_cast<size_t>(content.selected)].detail : std::string();
        const std::string rank = content.lines.empty() ? std::string() : content.lines.front();
        const std::string next = album + '\n' + artist + '\n' + rank;
        const int w = static_cast<int>(layout.width), h = static_cast<int>(layout.strip);
        if (next != caption || !strip) {
            caption = next;
            Canvas canvas;
            canvas.resize(w, h);
            const WindowStyle& colors = style->window;
            canvas.clear({14, 13, 13, 255});
            const auto found = style->fonts.find(colors.font);
            const Font* font = found == style->fonts.end() ? nullptr : found->second.get();
            const float big = static_cast<float>(h) * 0.30f, small = static_cast<float>(h) * 0.20f;
            const float room = layout.width - 2 * layout.closeWidth;
            drawText(canvas, {font, big, 0, colors.accent}, album,
                     {layout.closeWidth, h * 0.02f, room, h * 0.42f}, Align::Center);
            drawText(canvas, {font, small, 0, {230, 230, 230, 255}}, artist,
                     {layout.closeWidth, h * 0.44f, room, h * 0.28f}, Align::Center);
            drawText(canvas, {font, small * 0.85f, 0, {150, 150, 150, 255}}, rank,
                     {layout.closeWidth, h * 0.70f, room, h * 0.26f}, Align::Center);
            const Box button{layout.width - layout.closeWidth * 0.92f, h * 0.18f, layout.closeWidth * 0.82f, h * 0.60f};
            canvas.fill(button, Paint::solid({48, 45, 42, 255}), h * 0.18f);
            drawText(canvas, {font, small, 2, {240, 240, 240, 255}}, closeText, button, Align::Center);
            if (strip) {
                glDeleteTextures(1, &strip);
            }
            strip = upload(canvas.image().rgba.data(), w, h);
        }
        const float left = -layout.width / 2, bottom = -layout.height / 2, top = bottom + layout.strip;
        const float corner[4][3] = {{left, top, 0}, {-left, top, 0}, {left, bottom, 0}, {-left, bottom, 0}};
        const float uv[4][3] = {{0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}};
        glBindTexture(GL_TEXTURE_2D, strip);
        glUniform1f(light, 1);
        quad(corner, uv);
    }
};

CarouselGles::CarouselGles() = default;

CarouselGles::~CarouselGles() {
    close();
}

bool CarouselGles::isOpen() const {
    return impl_ != nullptr;
}

const CarouselLayout& CarouselGles::layout() const {
    static const CarouselLayout none;
    return impl_ ? impl_->layout : none;
}

bool CarouselGles::open(const Style& style, int rotation, std::string& error, SDL_Window* over) {
    if (!over) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "kmsdrm");
    }
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");       // ANGLE, livré avec l'application
#endif
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        error = std::string("carrousel 3D : ") + SDL_GetError();
        return false;
    }
    auto impl = std::make_unique<Impl>();
    impl->style = &style;
    impl->rotation = rotation;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#ifdef __ANDROID__
    impl->borrowed = over != nullptr;
#endif
    if (impl->borrowed) {
        SDL_DestroyWindowSurface(over);
        impl->window = over;
    } else if (over) {
        int x = 0, y = 0, w = 0, h = 0;
        SDL_GetWindowPosition(over, &x, &y);
        SDL_GetWindowSize(over, &w, &h);
        impl->window = SDL_CreateWindow("CDPlat-in3D", w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS);
        if (impl->window) {
            SDL_SetWindowParent(impl->window, over);
            SDL_SetWindowPosition(impl->window, x, y);
        }
    } else {
        impl->window = SDL_CreateWindow("CDPlat-in3D", 1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN);
    }
    impl->context = impl->window ? SDL_GL_CreateContext(impl->window) : nullptr;
    impl_ = std::move(impl);
    Impl& g = *impl_;
    if (!g.context) {
        error = std::string("carrousel 3D : ") + SDL_GetError();
        close();
        return false;
    }
    bool complete = true;
#define RESOLVE(type, name) g.name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name)); complete = complete && g.name;
    GL_FUNCTIONS(RESOLVE)
#undef RESOLVE
    if (!complete || !g.program(error)) {
        if (error.empty()) {
            error = "carrousel 3D : OpenGL ES 2.0 incomplet";
        }
        close();
        return false;
    }
    SDL_GL_SetSwapInterval(1);
    if (!over) {
        SDL_HideCursor();
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g.window, &w, &h);
    g.glViewport(0, 0, w, h);
    const bool sideways = rotation == 90 || rotation == 270;
    g.layout = CarouselLayout::forScreen(static_cast<float>(sideways ? h : w), static_cast<float>(sideways ? w : h));
    // Même sens que la sortie framebuffer : horaire
    static constexpr float kTurn[4][4] = {{1, 0, 0, 1}, {0, 1, -1, 0}, {-1, 0, 0, -1}, {0, -1, 1, 0}};
    const float (&m)[4] = kTurn[(rotation / 90) % 4];
    g.glUniform4f(g.turn, m[0], m[1], m[2], m[3]);
    g.glEnableVertexAttribArray(0);
    g.glEnableVertexAttribArray(1);
    g.glEnable(GL_BLEND);
    g.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    std::vector<uint8_t> disc(64 * 64 * 4, 255);       // pochette pas encore prête : un disque vierge
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float r = std::hypot(x - 31.5f, y - 31.5f);
            std::memset(&disc[static_cast<size_t>(y * 64 + x) * 4], r < 28 && r > 6 ? 150 : 50, 3);
        }
    }
    g.blank = g.upload(disc.data(), 64, 64);
    return true;
}

void CarouselGles::close() {
    if (!impl_) {
        return;
    }
    // Le contexte emporte ses textures et son programme
    if (impl_->context) {
        SDL_GL_DestroyContext(impl_->context);
    }
    if (impl_->window && !impl_->borrowed) {
        SDL_DestroyWindow(impl_->window);
    }
    impl_.reset();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool CarouselGles::pumpEvents() {
    // Les contacts viennent de la sortie framebuffer ; ceux de SDL sont seulement vidés
    SDL_Event event;
    bool keep = true;
    while (SDL_PollEvent(&event)) {
        keep = keep && event.type != SDL_EVENT_QUIT;
    }
    return keep;
}

bool CarouselGles::draw(const Window& content, const std::string& closeText) {
    if (!impl_) {
        return false;
    }
    Impl& g = *impl_;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::min(0.1f, std::chrono::duration<float>(now - g.last).count());
    g.last = now;
    const bool first = g.shown < 0;
    const float goal = static_cast<float>(content.position);
    if (first || std::fabs(goal - g.shown) > 6) {
        g.shown = first ? goal : goal - std::copysign(3.0f, goal - g.shown);
    }
    const bool moving = std::fabs(goal - g.shown) > 0.003f;
    g.shown = moving ? g.shown + (goal - g.shown) * std::min(1.0f, dt * 10) : goal;

    // Textures des albums présents ; une seule envoyée par image
    std::set<const uint8_t*> wanted;
    const Picture* send = nullptr;
    bool more = false;
    for (const ListItem& item : content.items) {
        const Picture& art = item.picture;
        if (!art.rgba || art.width <= 0 || art.height <= 0) {
            continue;
        }
        wanted.insert(art.rgba->data());
        if (!g.textures.count(art.rgba->data())) {
            more = send != nullptr;
            send = send ? send : &art;
        }
    }
    for (auto it = g.textures.begin(); it != g.textures.end();) {
        if (!wanted.count(it->first)) {
            g.glDeleteTextures(1, &it->second.id);
            it = g.textures.erase(it);
        } else {
            ++it;
        }
    }
    const bool changed = first || moving || send || content.position != g.target || wanted.size() != g.art;
    g.target = content.position;
    g.art = wanted.size();
    if (!changed) {
        return false;
    }
    if (send) {
        g.textures[send->rgba->data()] = {g.upload(send->rgba->data(), send->width, send->height), send->rgba};
    }

    g.glClearColor(14 / 255.0f, 13 / 255.0f, 13 / 255.0f, 1);
    g.glClear(GL_COLOR_BUFFER_BIT);
    std::vector<std::pair<float, GLuint>> covers;
    for (int i = 0; i < static_cast<int>(content.items.size()); ++i) {
        const Picture& art = content.items[static_cast<size_t>(i)].picture;
        const float offset = goal + static_cast<float>(i - content.selected) - g.shown;
        const auto texture = art.rgba ? g.textures.find(art.rgba->data()) : g.textures.end();
        covers.emplace_back(offset, texture == g.textures.end() ? g.blank : texture->second.id);
    }
    std::sort(covers.begin(), covers.end(),
              [](const auto& a, const auto& b) { return std::fabs(a.first) > std::fabs(b.first); });
    for (const auto& [offset, texture] : covers) {
        g.cover(offset, texture);
    }
    g.drawStrip(content, closeText);
    SDL_GL_SwapWindow(g.window);
    return moving || more;
}

} // namespace cdpstyle
