// Framebuffer Linux (/dev/fb0) avec souris et écran tactile par evdev : sortie du Raspberry Pi.
// Ni OpenGL ni SDL vidéo : le pilote graphique KMS n'est pas nécessaire (le framebuffer reste là).
#include "platform.h"

#ifdef __linux__

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>

namespace fb2d {

namespace {

bool testBit(const unsigned long* bits, int bit) {
    return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1UL;
}

// Flèche de souris : '#' contour noir, '.' remplissage blanc
const char* const kCursor[] = {
    "#           ", "##          ", "#.#         ", "#..#        ", "#...#       ", "#....#      ",
    "#.....#     ", "#......#    ", "#.......#   ", "#........#  ", "#.....#####", "#..#..#     ",
    "#.# #..#    ", "##  #..#    ", "#    #..#   ", "     #..#   ", "      ##    ",
};
constexpr int kCursorWidth = 12;
constexpr int kCursorHeight = 17;

struct Device {
    int fd{-1};
    bool touch{false};
    bool mouse{false};
    int minX{0}, maxX{1}, minY{0}, maxY{1};
    // Contact en cours de lecture
    int x{0}, y{0};
    bool down{false}, wasDown{false}, moved{false};
};

class FramebufferPlatform : public IPlatform {
public:
    explicit FramebufferPlatform(std::string device) : path_(device.empty() ? "/dev/fb0" : device) {}
    ~FramebufferPlatform() override {
        for (const Device& d : devices_) {
            ::close(d.fd);
        }
        if (map_) {
            munmap(map_, length_);
        }
        if (fd_ >= 0) {
            ::close(fd_);
        }
        if (wake_ >= 0) {
            ::close(wake_);
        }
        if (tty_ >= 0) {
            ioctl(tty_, KDSETMODE, KD_TEXT);   // rend la console au texte
            ::close(tty_);
        }
    }

    bool open(std::string& error) override {
        fd_ = ::open(path_.c_str(), O_RDWR);
        if (fd_ < 0) {
            error = "framebuffer " + path_ + " illisible (groupe video ?)";
            return false;
        }
        fb_var_screeninfo var{};
        fb_fix_screeninfo fix{};
        if (ioctl(fd_, FBIOGET_VSCREENINFO, &var) < 0 || ioctl(fd_, FBIOGET_FSCREENINFO, &fix) < 0) {
            error = "framebuffer : mode illisible";
            return false;
        }
        width_ = static_cast<int>(var.xres);
        height_ = static_cast<int>(var.yres);
        bpp_ = static_cast<int>(var.bits_per_pixel);
        stride_ = static_cast<int>(fix.line_length);
        offsetX_ = static_cast<int>(var.xoffset);
        offsetY_ = static_cast<int>(var.yoffset);
        redShift_ = static_cast<int>(var.red.offset);
        greenShift_ = static_cast<int>(var.green.offset);
        blueShift_ = static_cast<int>(var.blue.offset);
        if (bpp_ != 32 && bpp_ != 16) {
            error = "framebuffer : " + std::to_string(bpp_) + " bits par pixel non pris en charge";
            return false;
        }
        length_ = fix.smem_len;
        map_ = static_cast<uint8_t*>(mmap(nullptr, length_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0));
        if (map_ == MAP_FAILED) {
            map_ = nullptr;
            error = "framebuffer : projection en mémoire impossible";
            return false;
        }
        // Écran tout noir : les bandes autour d'une image plus petite ne gardent pas le texte de la console
        std::memset(map_, 0, length_);
        wake_ = eventfd(0, EFD_NONBLOCK);
        // Console en mode graphique : le texte (curseur clignotant, invite) ne repeint plus l'écran.
        // Sans effet, sans gravité, si la console n'est pas accessible
        for (const char* name : {"/dev/tty0", "/dev/tty1", "/dev/tty"}) {
            tty_ = ::open(name, O_RDWR);
            if (tty_ >= 0 && ioctl(tty_, KDSETMODE, KD_GRAPHICS) == 0) {
                break;
            }
            if (tty_ >= 0) {
                ::close(tty_);
                tty_ = -1;
            }
        }
        ioctl(fd_, FBIOBLANK, FB_BLANK_UNBLANK);
        openInputs();
        cursorX_ = static_cast<float>(width_ / 2);
        cursorY_ = static_cast<float>(height_ / 2);
        return true;
    }
    int width() const override { return width_; }
    int height() const override { return height_; }

    void present(const Canvas& canvas, const IRect& area) override {
        canvas_ = &canvas;
        const IRect r = area.intersect(canvas.bounds()).intersect({0, 0, width_, height_});
        if (r.w == canvas.width() && r.h == canvas.height()) {
            // Image entière : le noyau a pu éteindre l'écran (console), on le rallume
            ioctl(fd_, FBIOBLANK, FB_BLANK_UNBLANK);
        }
        if (r.empty()) {
            return;
        }
        // L'image est centrée si l'écran est plus grand que l'image
        const int shiftX = std::max(0, (width_ - canvas.width()) / 2);
        const int shiftY = std::max(0, (height_ - canvas.height()) / 2);
        for (int y = r.y; y < r.bottom(); ++y) {
            if (y + shiftY >= height_) {
                break;
            }
            const uint8_t* s = canvas.image().at(r.x, y);
            uint8_t* t = pixel(r.x + shiftX, y + shiftY);
            for (int x = 0; x < r.w && r.x + x + shiftX < width_; ++x, s += 4) {
                put(t, x, s[0], s[1], s[2]);
            }
        }
        if (mouse_) {
            drawCursor({r.x + shiftX, r.y + shiftY, r.w, r.h});
        }
    }

    void poll(std::vector<InputEvent>& events, int timeoutMs) override {
        std::vector<pollfd> fds;
        for (const Device& d : devices_) {
            fds.push_back({d.fd, POLLIN, 0});
        }
        fds.push_back({wake_, POLLIN, 0});
        if (::poll(fds.data(), fds.size(), timeoutMs) <= 0) {
            return;
        }
        if (fds.back().revents & POLLIN) {
            uint64_t counter;
            if (::read(wake_, &counter, sizeof(counter)) < 0) {
                // rien à relever
            }
        }
        for (size_t i = 0; i < devices_.size(); ++i) {
            if (fds[i].revents & POLLIN) {
                readDevice(devices_[i], events);
            }
        }
    }

    void wake() override {
        const uint64_t one = 1;
        if (wake_ >= 0 && ::write(wake_, &one, sizeof(one)) < 0) {
            // le prochain délai d'attente suffira
        }
    }

private:
    uint8_t* pixel(int x, int y) {
        return map_ + static_cast<size_t>(y + offsetY_) * stride_ + static_cast<size_t>(x + offsetX_) * (bpp_ / 8);
    }
    void put(uint8_t* row, int index, uint8_t r, uint8_t g, uint8_t b) {
        if (bpp_ == 32) {
            auto* p = reinterpret_cast<uint32_t*>(row) + index;
            *p = (static_cast<uint32_t>(r) << redShift_) | (static_cast<uint32_t>(g) << greenShift_) |
                 (static_cast<uint32_t>(b) << blueShift_);
        } else {
            auto* p = reinterpret_cast<uint16_t*>(row) + index;
            *p = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }

    void drawCursor(const IRect& dirty) {
        const IRect box{static_cast<int>(cursorX_), static_cast<int>(cursorY_), kCursorWidth, kCursorHeight};
        const IRect part = box.intersect(dirty).intersect({0, 0, width_, height_});
        for (int y = part.y; y < part.bottom(); ++y) {
            for (int x = part.x; x < part.right(); ++x) {
                const char c = kCursor[y - box.y][x - box.x];
                if (c == '#' || c == '.') {
                    const uint8_t v = c == '#' ? 0 : 255;
                    put(pixel(x, y), 0, v, v, v);
                }
            }
        }
    }

    void moveCursor(float dx, float dy) {
        const IRect old{static_cast<int>(cursorX_), static_cast<int>(cursorY_), kCursorWidth, kCursorHeight};
        cursorX_ = std::clamp(cursorX_ + dx, 0.0f, static_cast<float>(width_ - 1));
        cursorY_ = std::clamp(cursorY_ + dy, 0.0f, static_cast<float>(height_ - 1));
        if (canvas_) {
            // Restaure le dessous, puis pose la flèche à sa nouvelle place
            const int shiftX = std::max(0, (width_ - canvas_->width()) / 2);
            const int shiftY = std::max(0, (height_ - canvas_->height()) / 2);
            present(*canvas_, {old.x - shiftX, old.y - shiftY, old.w, old.h});
        }
        drawCursor({0, 0, width_, height_});
    }

    void openInputs() {
        DIR* dir = opendir("/dev/input");
        if (!dir) {
            return;
        }
        while (const dirent* entry = readdir(dir)) {
            if (std::strncmp(entry->d_name, "event", 5) != 0) {
                continue;
            }
            const std::string file = std::string("/dev/input/") + entry->d_name;
            const int fd = ::open(file.c_str(), O_RDONLY | O_NONBLOCK);
            if (fd < 0) {
                continue;
            }
            unsigned long events[(EV_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
            unsigned long abs[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
            unsigned long rel[(REL_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
            ioctl(fd, EVIOCGBIT(0, sizeof(events)), events);
            ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
            ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel)), rel);
            Device d;
            d.fd = fd;
            const bool hasAbs = testBit(events, EV_ABS) && testBit(abs, ABS_X) && testBit(abs, ABS_Y);
            const bool hasMt = testBit(events, EV_ABS) && testBit(abs, ABS_MT_POSITION_X);
            if (hasAbs || hasMt) {
                d.touch = true;
                input_absinfo info{};
                ioctl(fd, EVIOCGABS(hasMt ? ABS_MT_POSITION_X : ABS_X), &info);
                d.minX = info.minimum;
                d.maxX = std::max(info.maximum, info.minimum + 1);
                ioctl(fd, EVIOCGABS(hasMt ? ABS_MT_POSITION_Y : ABS_Y), &info);
                d.minY = info.minimum;
                d.maxY = std::max(info.maximum, info.minimum + 1);
            } else if (testBit(events, EV_REL) && testBit(rel, REL_X) && testBit(rel, REL_Y)) {
                d.mouse = true;
                mouse_ = true;
            } else {
                ::close(fd);
                continue;
            }
            devices_.push_back(d);
        }
        closedir(dir);
    }

    void readDevice(Device& d, std::vector<InputEvent>& out) {
        input_event ev[32];
        for (;;) {
            const ssize_t n = ::read(d.fd, ev, sizeof(ev));
            if (n <= 0) {
                return;
            }
            for (size_t i = 0; i < static_cast<size_t>(n) / sizeof(input_event); ++i) {
                handle(d, ev[i], out);
            }
        }
    }

    void handle(Device& d, const input_event& e, std::vector<InputEvent>& out) {
        InputEvent in;
        if (e.type == EV_ABS && d.touch) {
            const bool x = e.code == ABS_X || e.code == ABS_MT_POSITION_X;
            const bool y = e.code == ABS_Y || e.code == ABS_MT_POSITION_Y;
            if (x) {
                d.x = e.value;
                d.moved = true;
            } else if (y) {
                d.y = e.value;
                d.moved = true;
            } else if (e.code == ABS_MT_TRACKING_ID) {
                d.down = e.value >= 0;
            }
        } else if (e.type == EV_KEY && (e.code == BTN_TOUCH || e.code == BTN_LEFT)) {
            d.down = e.value != 0;
        } else if (e.type == EV_REL && d.mouse) {
            if (e.code == REL_X) {
                moveCursor(static_cast<float>(e.value), 0);
                d.moved = true;
            } else if (e.code == REL_Y) {
                moveCursor(0, static_cast<float>(e.value));
                d.moved = true;
            } else if (e.code == REL_WHEEL && e.value != 0) {
                in.type = InputEvent::Type::Wheel;
                in.x = cursorX_ - shiftX();
                in.y = cursorY_ - shiftY();
                in.direction = e.value > 0 ? -1 : 1;
                out.push_back(in);
            }
        } else if (e.type == EV_SYN && e.code == SYN_REPORT) {
            const float px = d.touch ? (static_cast<float>(d.x - d.minX) / (d.maxX - d.minX)) * width_ - shiftX()
                                     : cursorX_ - shiftX();
            const float py = d.touch ? (static_cast<float>(d.y - d.minY) / (d.maxY - d.minY)) * height_ - shiftY()
                                     : cursorY_ - shiftY();
            if (d.down && !d.wasDown) {
                in.type = InputEvent::Type::PointerDown;
            } else if (!d.down && d.wasDown) {
                in.type = InputEvent::Type::PointerUp;
            } else if (d.moved && d.down) {
                in.type = InputEvent::Type::PointerMove;
            } else {
                d.moved = false;
                return;
            }
            in.x = px;
            in.y = py;
            out.push_back(in);
            d.wasDown = d.down;
            d.moved = false;
        }
    }

    float shiftX() const { return canvas_ ? static_cast<float>(std::max(0, (width_ - canvas_->width()) / 2)) : 0.0f; }
    float shiftY() const { return canvas_ ? static_cast<float>(std::max(0, (height_ - canvas_->height()) / 2)) : 0.0f; }

    std::string path_;
    int fd_{-1};
    int wake_{-1};
    int tty_{-1};
    uint8_t* map_{nullptr};
    size_t length_{0};
    int width_{0}, height_{0}, bpp_{32}, stride_{0}, offsetX_{0}, offsetY_{0};
    int redShift_{16}, greenShift_{8}, blueShift_{0};
    std::vector<Device> devices_;
    bool mouse_{false};
    float cursorX_{0}, cursorY_{0};
    const Canvas* canvas_{nullptr};
};

} // namespace

std::unique_ptr<IPlatform> makeFramebufferPlatform(const std::string& device) {
    return std::make_unique<FramebufferPlatform>(device);
}

} // namespace fb2d

#else

namespace fb2d {
std::unique_ptr<IPlatform> makeFramebufferPlatform(const std::string&) { return nullptr; }
} // namespace fb2d

#endif
