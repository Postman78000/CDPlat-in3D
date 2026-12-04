#include "gl_window.h"
#include "plugins/common/ui_pack/messages.h"

// Seul SDL_SetMainReady() est voulu : SDL ne doit pas remplacer main()
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <vector>

namespace cdp3d {

namespace {
void* resolve(const char* name) {
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}
}

bool GlWindow::create(const WindowOptions& options, std::string& error) {
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        // L'exécutable garde son propre main() : le plugin n'utilise pas SDL_main
        SDL_SetMainReady();
        // OpenGL ES par EGL partout ; sous Windows, ce sont les DLL d'ANGLE
        SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
        // Les contacts tactiles ne doivent pas produire en plus des clics
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
        // Le clic qui donne le focus à la fenêtre agit aussi sur l'interface
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        // Les signaux restent gérés par l'hôte
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            error = cdpack::journalText("journal.hote.sdl", {{"detail", SDL_GetError()}});
            return false;
        }
    }
    // Sans anticrénelage puis avec 16 bits de profondeur si refusé
    const int attempts[][2] = {{options.samples, 24}, {0, 24}, {0, 16}};
    for (const auto& attempt : attempts) {
        if (tryCreate(options, attempt[0], attempt[1], error)) {
            return true;
        }
    }
    return false;
}

bool GlWindow::tryCreate(const WindowOptions& options, int samples, int depthBits,
                         std::string& error) {
    destroy();
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, depthBits);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples > 0 ? 1 : 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);

    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                            SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options.hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    if (options.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
    window_ = SDL_CreateWindow(options.title, options.width, options.height, flags);
    if (!window_) {
        error = cdpack::journalText("journal.hote.fenetre_gl", {{"detail", SDL_GetError()}});
        return false;
    }
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) {
        error = cdpack::journalText("journal.hote.contexte_gl", {{"detail", SDL_GetError()}});
        destroy();
        return false;
    }
    std::string missing;
    if (!loadGl(resolve, missing)) {
        error = cdpack::journalText("journal.hote.fonction_gl", {{"nom", missing}});
        destroy();
        return false;
    }
    samples_ = samples;
    return true;
}

void GlWindow::destroy() {
    if (context_) {
        SDL_GL_DestroyContext(context_);
        context_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
}

void GlWindow::quit() {
    // Restaure aussi le mode d'affichage et la console en DRM/KMS
    SDL_Quit();
}

std::string GlWindow::glString(GLenum name) const {
    const GLubyte* value = gl.GetString(name);
    return value ? reinterpret_cast<const char*>(value) : "";
}

void GlWindow::pixelSize(int& width, int& height) const {
    SDL_GetWindowSizeInPixels(window_, &width, &height);
}

ImageData GlWindow::readPixels() const {
    int width = 0;
    int height = 0;
    pixelSize(width, height);
    ImageData image;
    image.resize(width, height);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
    const size_t stride = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height / 2; ++y) {
        std::swap_ranges(image.at(0, y), image.at(0, y) + stride, image.at(0, height - 1 - y));
    }
    for (size_t i = 3; i < image.rgba.size(); i += 4) {
        image.rgba[i] = 255;
    }
    return image;
}

} // namespace cdp3d
