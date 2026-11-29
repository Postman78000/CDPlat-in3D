/**
 * ir_sensor_test.cpp
 *
 * Test d'un capteur infrarouge (ex: VS1838B, TSOP38238) sur Orange Pi 4 Pro.
 * Connecté sur le pin physique 22 du connecteur 40 broches.
 *
 * Sur l'Orange Pi 4 Pro (Allwinner sun60i-a733) :
 *   Pin physique 22 = PL4 = r_pio (7025000.pinctrl) banque L offset 4
 *   Numéro sysfs    = gpiochip1_base (352) + 4 = 356  → /sys/class/gpio/gpio356
 *
 * Compilation :
 *   g++ -O2 -std=c++17 -o ir_sensor_test ir_sensor_test.cpp
 *
 * Utilisation :
 *   sudo ./ir_sensor_test
 *   sudo ./ir_sensor_test --gpio 356
 */

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <csignal>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

// ─── Configuration ────────────────────────────────────────────────────────────

// GPIO sysfs par défaut : gpiochip1 (r_pio, base=352) + PL4 (offset 4) = 356
// Pin physique 22 de l'Orange Pi 4 Pro.
static constexpr int DEFAULT_GPIO = 356;

// Silence entre deux fronts → fin de trame (µs)
static constexpr int FRAME_TIMEOUT_US = 12000; // 12 ms

// Nombre maximum d'impulsions par trame
static constexpr int MAX_PULSES = 200;

// ─── État global ──────────────────────────────────────────────────────────────

static volatile bool g_running = true;

static void onSignal(int) {
    g_running = false;
}

// ─── Structures ───────────────────────────────────────────────────────────────

struct Pulse {
    int64_t duration_us;
    int     level; // niveau APRÈS le front (0=bas, 1=haut)
};

// ─── Helpers sysfs GPIO ───────────────────────────────────────────────────────

static bool writeFile(const std::string& path, const std::string& value) {
    std::ofstream f(path);
    if (!f) {
        std::cerr << "[ERREUR] Impossible d'écrire dans " << path
                  << " : " << strerror(errno) << '\n';
        return false;
    }
    f << value;
    return static_cast<bool>(f);
}

static bool gpioExport(int gpio) {
    const std::string gpioPath = "/sys/class/gpio/gpio" + std::to_string(gpio);
    if (access(gpioPath.c_str(), F_OK) == 0) return true;
    return writeFile("/sys/class/gpio/export", std::to_string(gpio));
}

static bool gpioUnexport(int gpio) {
    return writeFile("/sys/class/gpio/unexport", std::to_string(gpio));
}

static bool gpioSetDirection(int gpio, const std::string& dir) {
    return writeFile("/sys/class/gpio/gpio" + std::to_string(gpio) + "/direction", dir);
}

static bool gpioSetEdge(int gpio, const std::string& edge) {
    return writeFile("/sys/class/gpio/gpio" + std::to_string(gpio) + "/edge", edge);
}

static int gpioOpenValue(int gpio) {
    const std::string path = "/sys/class/gpio/gpio" + std::to_string(gpio) + "/value";
    int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
    if (fd < 0)
        std::cerr << "[ERREUR] open(" << path << ") : " << strerror(errno) << '\n';
    return fd;
}

static bool gpioReadLevel(int fd, int& level) {
    char b[2] = {0, 0};
    if (lseek(fd, 0, SEEK_SET) < 0) return false;
    ssize_t n = read(fd, b, 1);
    if (n <= 0) return false;
    level = (b[0] == '1') ? 1 : 0;
    return true;
}

// ─── Décodage NEC ─────────────────────────────────────────────────────────────

static bool approx(int64_t us, int ref, float tol = 0.40f) {
    return us > static_cast<int64_t>(ref * (1.0f - tol))
        && us < static_cast<int64_t>(ref * (1.0f + tol));
}

static void decodeNEC(const std::vector<Pulse>& pulses) {
    // Protocole NEC : leader ~9ms bas + ~4.5ms haut, puis 32 bits LSB en premier.
    // Le récepteur IR inverse le signal : mark (IR actif) → niveau bas sur la broche.
    if (pulses.size() < 4) return;

    size_t i = 0;
    while (i + 1 < pulses.size()) {
        if (approx(pulses[i].duration_us, 9000, 0.20f) &&
            approx(pulses[i+1].duration_us, 4500, 0.20f)) break;
        ++i;
    }
    if (i + 1 >= pulses.size()) {
        std::cout << "  [NEC] Leader introuvable.\n";
        return;
    }

    i += 2;
    uint32_t data = 0;
    int bits = 0;

    while (i + 1 < pulses.size() && bits < 32) {
        int64_t mark  = pulses[i].duration_us;
        int64_t space = pulses[i+1].duration_us;
        if (!approx(mark, 562, 0.50f)) break;
        if      (approx(space, 562,  0.50f)) data = (data >> 1);
        else if (approx(space, 1687, 0.50f)) data = (data >> 1) | 0x80000000u;
        else break;
        ++bits;
        i += 2;
    }

    if (bits == 32) {
        uint8_t addr    =  data        & 0xFF;
        uint8_t addrInv = (data >>  8) & 0xFF;
        uint8_t cmd     = (data >> 16) & 0xFF;
        uint8_t cmdInv  = (data >> 24) & 0xFF;
        std::cout << "  [NEC] Adresse=0x" << std::hex << (int)addr
                  << (addr == (uint8_t)(~addrInv) ? "" : " (erreur parité addr)")
                  << "  Commande=0x" << (int)cmd
                  << (cmd  == (uint8_t)(~cmdInv)  ? "" : " (erreur parité cmd)")
                  << std::dec << '\n';
    } else {
        std::cout << "  [NEC] Décodage incomplet (" << bits << "/32 bits lus).\n";
    }
}

// ─── Affichage d'une trame ────────────────────────────────────────────────────

static void printFrame(const std::vector<Pulse>& pulses, int frameIndex) {
    std::cout << "\n── Trame #" << frameIndex
              << " (" << pulses.size() << " impulsions) ──\n";
    int64_t total = 0;
    for (size_t j = 0; j < pulses.size(); ++j) {
        total += pulses[j].duration_us;
        std::cout << "  [" << j << "] "
                  << (pulses[j].level == 0 ? "BAS " : "HAUT")
                  << "  " << pulses[j].duration_us << " µs\n";
    }
    std::cout << "  Durée totale : " << total << " µs\n";
    decodeNEC(pulses);
}

// ─── Programme principal ──────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    int gpio = DEFAULT_GPIO;
    bool usePollingMode = true;

    for (int a = 1; a < argc; ++a) {
        if ((strcmp(argv[a], "--gpio") == 0 || strcmp(argv[a], "-g") == 0) && a+1 < argc)
            gpio = std::stoi(argv[++a]);
        else if (strcmp(argv[a], "--mode") == 0 && a+1 < argc) {
            std::string mode = argv[++a];
            usePollingMode = (mode != "edge");
        }
        else if (strcmp(argv[a], "--help") == 0 || strcmp(argv[a], "-h") == 0) {
            std::cout << "Usage: " << argv[0] << " [--gpio <n>] [--mode edge|poll]\n"
                      << "  --gpio <n>  Numéro GPIO sysfs (défaut: " << DEFAULT_GPIO
                      << " = PL4 = pin physique 22)\n"
                      << "  --mode      edge (interruptions) ou poll (scrutation, défaut)\n";
            return 0;
        }
    }

    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);

    std::cout << "=== Test capteur IR — GPIO " << gpio
              << " (PL4 / pin physique 22, Orange Pi 4 Pro) ===\n"
              << "Appuyez sur Ctrl+C pour quitter.\n\n";

    // ── Initialisation GPIO ──
    if (!gpioExport(gpio)) return 1;
    // Petite pause pour laisser le kernel créer les fichiers sysfs
    usleep(100000);
    if (!gpioSetDirection(gpio, "in"))  { gpioUnexport(gpio); return 1; }
    if (!gpioSetEdge(gpio, usePollingMode ? "none" : "both")) {
        gpioUnexport(gpio);
        return 1;
    }

    int fd = gpioOpenValue(gpio);
    if (fd < 0) { gpioUnexport(gpio); return 1; }

    char buf[4] = {0, 0, 0, 0};

    std::cout << "GPIO " << gpio << " initialisé (direction=in, mode="
              << (usePollingMode ? "poll" : "edge") << ").\n"
              << "En attente de signaux IR...\n";

    struct pollfd pfd{};
    pfd.fd     = fd;
    pfd.events = POLLPRI | POLLERR;

    std::vector<Pulse> frame;
    frame.reserve(MAX_PULSES);
    int frameIndex = 0;
    bool firstEdge = true;
    int lastLevel = -1;

    if (!usePollingMode) {
        (void)read(fd, buf, sizeof(buf));
    } else {
        if (!gpioReadLevel(fd, lastLevel)) {
            std::cerr << "[ERREUR] Lecture initiale GPIO impossible.\n";
            close(fd);
            gpioUnexport(gpio);
            return 1;
        }
        std::cout << "Niveau initial: " << lastLevel << '\n';
    }

    auto lastEdge = std::chrono::steady_clock::now();

    while (g_running) {
        int timeout_ms = frame.empty() ? (usePollingMode ? 5 : -1) : (FRAME_TIMEOUT_US / 1000 + 1);
        int ret = usePollingMode ? 0 : poll(&pfd, 1, timeout_ms);
        auto now = std::chrono::steady_clock::now();

        if (!usePollingMode && ret < 0) {
            if (errno == EINTR) continue;
            std::cerr << "[ERREUR] poll : " << strerror(errno) << '\n';
            break;
        }

        // Timeout → fin de trame
        if (!usePollingMode && ret == 0) {
            if (!frame.empty()) {
                printFrame(frame, ++frameIndex);
                frame.clear();
            }
            firstEdge = true;
            continue;
        }

        int level = -1;
        bool edgeDetected = false;

        if (!usePollingMode) {
            if (pfd.revents & (POLLPRI | POLLERR)) {
                lseek(fd, 0, SEEK_SET);
                ssize_t n = read(fd, buf, sizeof(buf) - 1);
                if (n > 0) {
                    buf[n] = '\0';
                    level = (buf[0] == '1') ? 1 : 0;
                    edgeDetected = true;
                }
            }
        } else {
            if (gpioReadLevel(fd, level) && level != lastLevel) {
                edgeDetected = true;
                lastLevel = level;
            }
            if (!frame.empty()) {
                int64_t sinceLastUs = std::chrono::duration_cast<std::chrono::microseconds>(
                    now - lastEdge).count();
                if (sinceLastUs >= FRAME_TIMEOUT_US) {
                    printFrame(frame, ++frameIndex);
                    frame.clear();
                    firstEdge = true;
                }
            }
            usleep(120);
        }

        if (edgeDetected) {
            int64_t duration_us = std::chrono::duration_cast<std::chrono::microseconds>(
                now - lastEdge).count();
            lastEdge = now;

            if (firstEdge) {
                firstEdge = false;
            } else {
                if (frame.size() < static_cast<size_t>(MAX_PULSES)) {
                    frame.push_back({duration_us, level});
                }
                std::cout << "  Front → " << (level == 0 ? "BAS " : "HAUT")
                          << "  durée: " << duration_us << " µs\n" << std::flush;
            }
        }
    }

    if (!frame.empty())
        printFrame(frame, ++frameIndex);

    std::cout << "\nArrêt. Nettoyage GPIO " << gpio << ".\n";
    close(fd);
    gpioSetEdge(gpio, "none");
    gpioUnexport(gpio);
    return 0;
}
