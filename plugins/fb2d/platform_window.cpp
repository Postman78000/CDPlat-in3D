// Fenêtre SDL : sortie de développement de l'interface 2D (logiciel seul, sans OpenGL)
#include "platform.h"

#include "gles_core/keymap.h"

#include <SDL3/SDL.h>

#include <cstring>

namespace fb2d {

namespace {

class WindowPlatform : public IPlatform {
public:
    WindowPlatform(int width, int height, std::string title)
        : width_(width), height_(height), title_(std::move(title)) {}
    ~WindowPlatform() override {
        if (window_) {
            SDL_DestroyWindow(window_);
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    bool open(std::string& error) override {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            error = std::string("SDL : ") + SDL_GetError();
            return false;
        }
        window_ = SDL_CreateWindow(title_.c_str(), width_, height_, 0);
        if (!window_) {
            error = std::string("fenêtre : ") + SDL_GetError();
            return false;
        }
        wakeEvent_ = SDL_RegisterEvents(1);
        return true;
    }
    int width() const override { return width_; }
    int height() const override { return height_; }

    void present(const Canvas& canvas, const IRect& area) override {
        SDL_Surface* surface = SDL_GetWindowSurface(window_);
        if (!surface) {
            return;
        }
        const IRect r = area.intersect(canvas.bounds());
        if (r.empty()) {
            return;
        }
        SDL_LockSurface(surface);
        for (int y = r.y; y < r.bottom() && y < surface->h; ++y) {
            const uint8_t* source = canvas.image().at(r.x, y);
            auto* target = static_cast<uint8_t*>(surface->pixels) + static_cast<size_t>(y) * surface->pitch +
                           static_cast<size_t>(r.x) * 4;
            // RGBA -> BGRX (XRGB8888 en mémoire petit-boutiste)
            for (int x = 0; x < r.w; ++x) {
                target[x * 4 + 0] = source[x * 4 + 2];
                target[x * 4 + 1] = source[x * 4 + 1];
                target[x * 4 + 2] = source[x * 4 + 0];
                target[x * 4 + 3] = 255;
            }
        }
        SDL_UnlockSurface(surface);
        const SDL_Rect rect{r.x, r.y, r.w, r.h};
        SDL_UpdateWindowSurfaceRects(window_, &rect, 1);
    }

    void poll(std::vector<InputEvent>& events, int timeoutMs) override {
        SDL_Event e;
        bool got = timeoutMs > 0 ? SDL_WaitEventTimeout(&e, timeoutMs) : SDL_PollEvent(&e);
        while (got) {
            InputEvent in;
            switch (e.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                in.type = InputEvent::Type::Quit;
                events.push_back(in);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    in.type = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? InputEvent::Type::PointerDown
                                                                    : InputEvent::Type::PointerUp;
                    in.x = e.button.x;
                    in.y = e.button.y;
                    events.push_back(in);
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                in.type = InputEvent::Type::PointerMove;
                in.x = e.motion.x;
                in.y = e.motion.y;
                events.push_back(in);
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                in.type = InputEvent::Type::Wheel;
                in.x = e.wheel.mouse_x;
                in.y = e.wheel.mouse_y;
                in.direction = e.wheel.y > 0 ? -1 : 1;   // SDL : y positif vers le haut
                events.push_back(in);
                break;
            case SDL_EVENT_KEY_DOWN:
                if (!e.key.repeat) {
                    in.type = InputEvent::Type::Key;
                    in.key = cdp3d::keyName(e.key.key);
                    in.ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
                    if (!in.key.empty()) {
                        events.push_back(in);
                    }
                }
                break;
            default:
                break;
            }
            got = SDL_PollEvent(&e);
        }
    }

    void wake() override {
        SDL_Event e;
        SDL_zero(e);
        e.type = wakeEvent_;
        SDL_PushEvent(&e);
    }

private:
    int width_, height_;
    std::string title_;
    SDL_Window* window_{nullptr};
    Uint32 wakeEvent_{0};
};

} // namespace

std::unique_ptr<IPlatform> makeWindowPlatform(int width, int height, const std::string& title) {
    return std::make_unique<WindowPlatform>(width, height, title);
}

} // namespace fb2d
