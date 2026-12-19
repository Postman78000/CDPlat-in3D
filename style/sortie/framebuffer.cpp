// Reprend la sortie de l'ancienne interface 2D (issue #34), essayée sur le Raspberry
#include "framebuffer.h"

#ifdef __linux__

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>

namespace cdpstyle {
namespace {

bool testBit(const unsigned long* bits, int bit) {
    return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1UL;
}

// Flèche de souris : '#' contour noir, '.' remplissage blanc
const char* const kCursor[] = {
    "#           ", "##          ", "#.#         ", "#..#        ", "#...#       ", "#....#      ",
    "#.....#     ", "#......#    ", "#.......#   ", "#........#  ", "#.....##### ", "#..#..#     ",
    "#.# #..#    ", "##  #..#    ", "#    #..#   ", "     #..#   ", "      ##    ",
};
constexpr int kCursorWidth = 12;
constexpr int kCursorHeight = 17;

} // namespace

Framebuffer::~Framebuffer() {
    for (const InputDevice& d : devices_) {
        ::close(d.fd);
    }
    if (map_) {
        munmap(map_, length_);
    }
    if (fd_ >= 0) {
        ::close(fd_);
    }
    if (tty_ >= 0) {
        ioctl(tty_, KDSETMODE, KD_TEXT);
        static const char show[] = "\033[?25h";
        if (::write(tty_, show, sizeof(show) - 1) < 0) {
            // rien à restaurer
        }
        ::close(tty_);
    }
}

bool Framebuffer::open(const std::string& device, bool azerty, std::string& error) {
    const std::string path = device.empty() ? "/dev/fb0" : device;
    fd_ = ::open(path.c_str(), O_RDWR);
    if (fd_ < 0) {
        error = "framebuffer " + path + " inaccessible (groupe video ?)";
        return false;
    }
    fb_var_screeninfo var{};
    fb_fix_screeninfo fix{};
    bool real = ioctl(fd_, FBIOGET_VSCREENINFO, &var) >= 0 && ioctl(fd_, FBIOGET_FSCREENINFO, &fix) >= 0;
    if (!real) {
        // Essais sans écran : un fichier ordinaire, sa géométrie donnée « 1024x600x16 »
        const char* geometry = std::getenv("CDPLAT_IN3D_FB_GEOMETRY");
        struct stat info{};
        int w = 0, h = 0, bits = 0;
        if (!geometry || std::sscanf(geometry, "%dx%dx%d", &w, &h, &bits) != 3 || w <= 0 || h <= 0 ||
            fstat(fd_, &info) != 0 || !S_ISREG(info.st_mode)) {
            error = "framebuffer : mode illisible";
            return false;
        }
        var.xres = static_cast<uint32_t>(w);
        var.yres = static_cast<uint32_t>(h);
        var.bits_per_pixel = static_cast<uint32_t>(bits);
        var.red = bits == 16 ? fb_bitfield{11, 5, 0} : fb_bitfield{16, 8, 0};
        var.green = bits == 16 ? fb_bitfield{5, 6, 0} : fb_bitfield{8, 8, 0};
        var.blue = bits == 16 ? fb_bitfield{0, 5, 0} : fb_bitfield{0, 8, 0};
        fix.line_length = static_cast<uint32_t>(w * bits / 8);
        fix.smem_len = fix.line_length * static_cast<uint32_t>(h);
        if (ftruncate(fd_, fix.smem_len) != 0) {
            error = "framebuffer : fichier d'essai non dimensionné";
            return false;
        }
    }
    if (var.bits_per_pixel != 32 && var.bits_per_pixel != 16) {
        error = "framebuffer : " + std::to_string(var.bits_per_pixel) + " bits par pixel non pris en charge";
        return false;
    }
    width_ = static_cast<int>(var.xres);
    height_ = static_cast<int>(var.yres);
    screenWidth_ = width_;
    screenHeight_ = height_;
    bytes_ = static_cast<int>(var.bits_per_pixel / 8);
    stride_ = static_cast<int>(fix.line_length);
    offsetX_ = static_cast<int>(var.xoffset);
    offsetY_ = static_cast<int>(var.yoffset);
    red_ = {static_cast<int>(var.red.offset), static_cast<int>(var.red.length)};
    green_ = {static_cast<int>(var.green.offset), static_cast<int>(var.green.length)};
    blue_ = {static_cast<int>(var.blue.offset), static_cast<int>(var.blue.length)};
    length_ = fix.smem_len;
    void* map = mmap(nullptr, length_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (map == MAP_FAILED) {
        error = "framebuffer : projection en mémoire impossible";
        return false;
    }
    map_ = static_cast<uint8_t*>(map);
    clear_ = true;
    decoder_ = std::make_unique<InputDecoder>(width_, height_, azerty);
    if (real) {
        // Console en mode graphique : son texte ne repeint plus l'écran. Sans effet si elle
        // n'est pas accessible
        // Sans droit sur le mode (lancement par SSH, par exemple), la console reste ouverte : le
        // curseur clignotant du texte est tout de même masqué
        int fallback = -1;
        for (const char* name : {"/dev/tty0", "/dev/tty1", "/dev/tty"}) {
            const int tty = ::open(name, O_RDWR);
            if (tty < 0) {
                continue;
            }
            if (ioctl(tty, KDSETMODE, KD_GRAPHICS) == 0) {
                tty_ = tty;
                break;
            }
            if (fallback < 0) {
                fallback = tty;
            } else {
                ::close(tty);
            }
        }
        if (tty_ >= 0 && fallback >= 0) {
            ::close(fallback);
            fallback = -1;
        }
        if (tty_ < 0) {
            tty_ = fallback;
        }
        if (tty_ >= 0) {
            static const char hide[] = "\033[?25l";
            if (::write(tty_, hide, sizeof(hide) - 1) < 0) {
                // console non accessible en écriture : le curseur reste visible
            }
        }
        unblank();
        hotplug_ = true;
        openInputs();
    }
    return true;
}

void Framebuffer::portrait() {
    // Proportions des maquettes portrait (412 × 915)
    const int narrow = height_ * 412 / 915;
    if (narrow <= 0 || narrow >= width_) {
        return;                 // l'écran est déjà debout
    }
    originX_ = (width_ - narrow) / 2;
    offsetX_ += originX_;
    width_ = narrow;
}

void Framebuffer::rotate(int degrees) {
    if (degrees != 0 && degrees != 90 && degrees != 180 && degrees != 270) {
        return;
    }
    offsetX_ -= originX_;       // la rotation vaut pour tout l'écran, pas pour la bande
    originX_ = 0;
    rotation_ = degrees;
    const bool turned = degrees == 90 || degrees == 270;
    width_ = turned ? screenHeight_ : screenWidth_;
    height_ = turned ? screenWidth_ : screenHeight_;
    clear_ = true;
    pointer_ = {};
    canvas_ = nullptr;          // l'ancienne image n'a plus la bonne disposition
    decoder_->rotate(degrees);
}

void Framebuffer::unblank() {
    ioctl(fd_, FBIOBLANK, FB_BLANK_UNBLANK);
}

void Framebuffer::put(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    // Moins de 8 bits par couleur : un tramage ordonné évite les anneaux dans les dégradés
    static constexpr int kDither[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const int threshold = kDither[y & 3][x & 3];
    const auto dithered = [threshold](uint8_t value, int bits) {
        return static_cast<uint8_t>(std::min(255, value + (threshold << (8 - bits)) / 16));
    };
    r = dithered(r, red_.size);
    g = dithered(g, green_.size);
    b = dithered(b, blue_.size);
    const uint32_t value = (static_cast<uint32_t>(r >> (8 - red_.size)) << red_.shift) |
                           (static_cast<uint32_t>(g >> (8 - green_.size)) << green_.shift) |
                           (static_cast<uint32_t>(b >> (8 - blue_.size)) << blue_.shift);
    if (rotation_ == 180) {
        x = width_ - 1 - x;
        y = height_ - 1 - y;
    } else if (rotation_) {
        const int across = rotation_ == 90 ? height_ - 1 - y : y;
        y = rotation_ == 90 ? x : width_ - 1 - x;
        x = across;
    }
    uint8_t* at = map_ + static_cast<size_t>(y + offsetY_) * static_cast<size_t>(stride_) +
                  static_cast<size_t>(x + offsetX_) * static_cast<size_t>(bytes_);
    if (bytes_ == 4) {
        std::memcpy(at, &value, 4);
    } else {
        const uint16_t narrow = static_cast<uint16_t>(value);
        std::memcpy(at, &narrow, 2);
    }
}

void Framebuffer::copy(const Canvas& canvas, const IRect& area) {
    const IRect r = area.intersect(canvas.bounds()).intersect({0, 0, width_, height_});
    for (int y = r.y; y < r.bottom(); ++y) {
        const uint8_t* s = canvas.image().rgba.data() +
                           (static_cast<size_t>(y) * static_cast<size_t>(canvas.width()) + static_cast<size_t>(r.x)) * 4;
        for (int x = r.x; x < r.right(); ++x, s += 4) {
            put(x, y, s[0], s[1], s[2]);
        }
    }
}

void Framebuffer::drawPointer() {
    const IRect box{static_cast<int>(decoder_->pointer().x) - originX_, static_cast<int>(decoder_->pointer().y), kCursorWidth,
                    kCursorHeight};
    const IRect part = box.intersect({0, 0, width_, height_});
    for (int y = part.y; y < part.bottom(); ++y) {
        for (int x = part.x; x < part.right(); ++x) {
            const char c = kCursor[y - box.y][x - box.x];
            if (c == '#' || c == '.') {
                const uint8_t v = c == '#' ? 0 : 255;
                put(x, y, v, v, v);
            }
        }
    }
    pointer_ = box;
}

void Framebuffer::present(const Canvas& canvas, const std::vector<IRect>& areas) {
    canvas_ = &canvas;
    if (clear_ && !areas.empty()) {
        clear_ = false;
        std::memset(map_, 0, length_);
    }
    for (const IRect& area : areas) {
        copy(canvas, area);
    }
    if (mouse_) {
        drawPointer();
    }
}

void Framebuffer::poll(std::vector<Input>& events, int timeoutMs) {
    if (hotplug_ && std::chrono::steady_clock::now() >= nextScan_) {
        openInputs();
    }
    std::vector<pollfd> fds;
    for (const InputDevice& d : devices_) {
        fds.push_back({d.fd, POLLIN, 0});
    }
    const size_t before = events.size();
    if (::poll(fds.data(), fds.size(), timeoutMs) <= 0) {
        return;
    }
    for (size_t i = 0; i < devices_.size(); ++i) {
        // Périphérique débranché : abandonné, sinon poll() reviendrait sans cesse
        if (fds[i].revents & (POLLERR | POLLHUP)) {
            ::close(devices_[i].fd);
            devices_[i].fd = -1;
            knownInputs_.erase(devices_[i].node);      // rebranché, il sera repris
            continue;
        }
        const size_t had = events.size();
        input_event event[32];
        ssize_t read = 0;
        while ((fds[i].revents & POLLIN) && (read = ::read(devices_[i].fd, event, sizeof(event))) > 0) {
            for (size_t k = 0; k < static_cast<size_t>(read) / sizeof(input_event); ++k) {
                decoder_->event(devices_[i], event[k].type, event[k].code, event[k].value, events);
            }
        }
        if (devices_[i].touch && events.size() > had && mouse_) {
            mouse_ = false;
            if (canvas_) {
                copy(*canvas_, pointer_);       // efface la flèche
            }
        }
    }
    devices_.erase(std::remove_if(devices_.begin(), devices_.end(),
                                  [](const InputDevice& d) { return d.fd < 0; }),
                   devices_.end());
    // Les entrées sont données sur tout l'écran : les ramener à la bande
    for (size_t i = before; originX_ && i < events.size(); ++i) {
        events[i].x -= static_cast<decltype(events[i].x)>(originX_);
    }
    if (decoder_->pointer().moved && canvas_) {
        decoder_->pointer().moved = false;
        mouse_ = true;
        copy(*canvas_, pointer_);       // restaure le dessous, puis pose la flèche à sa place
        drawPointer();
    }
}

void Framebuffer::openInputs() {
    nextScan_ = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    std::set<std::string> present;
    DIR* dir = opendir("/dev/input");
    if (!dir) {
        return;
    }
    while (const dirent* entry = readdir(dir)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        present.insert(entry->d_name);
        if (knownInputs_.count(entry->d_name)) {
            continue;
        }
        const std::string file = std::string("/dev/input/") + entry->d_name;
        const int fd = ::open(file.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            continue;
        }
        unsigned long events[(EV_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
        unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
        unsigned long abs[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
        unsigned long rel[(REL_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {};
        ioctl(fd, EVIOCGBIT(0, sizeof(events)), events);
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
        ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel)), rel);
        knownInputs_.insert(entry->d_name);
        InputDevice d;
        d.fd = fd;
        d.node = entry->d_name;
        const bool single = testBit(events, EV_ABS) && testBit(abs, ABS_X) && testBit(abs, ABS_Y) &&
                            testBit(keys, BTN_TOUCH);
        const bool multi = testBit(events, EV_ABS) && testBit(abs, ABS_MT_POSITION_X);
        if (single || multi) {
            d.touch = true;
            input_absinfo info{};
            ioctl(fd, EVIOCGABS(multi ? ABS_MT_POSITION_X : ABS_X), &info);
            d.minX = info.minimum;
            d.maxX = std::max(info.maximum, info.minimum + 1);
            ioctl(fd, EVIOCGABS(multi ? ABS_MT_POSITION_Y : ABS_Y), &info);
            d.minY = info.minimum;
            d.maxY = std::max(info.maximum, info.minimum + 1);
        } else if (testBit(events, EV_REL) && testBit(rel, REL_X) && testBit(rel, REL_Y)) {
            d.mouse = true;
        } else if (!testBit(keys, KEY_ENTER) && !testBit(keys, KEY_OK) && !testBit(keys, KEY_PLAYPAUSE)) {
            ::close(fd);        // ni pointeur ni clavier ni télécommande
            continue;
        }
        devices_.push_back(d);
    }
    closedir(dir);
    // Un numéro libéré peut être redonné à un autre périphérique
    for (auto it = knownInputs_.begin(); it != knownInputs_.end();) {
        it = present.count(*it) ? std::next(it) : knownInputs_.erase(it);
    }
}

} // namespace cdpstyle

#endif
