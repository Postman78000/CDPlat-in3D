/**
 * Système de gestion de souris multi-thread low-level avec support complet
 * - Boutons gauche, droit et molette
 * - Événements appuyé/relâché
 * - Gestion de la molette
 * - Thread de polling indépendant
 * - Queue d'événements thread-safe
 */

#ifndef MOUSE_INPUT_V2_H
#define MOUSE_INPUT_V2_H

#include <string>
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <dirent.h>
#include <cstring>
#include <chrono>
#include <thread>
#include <mutex>
#include <queue>
#include <atomic>
#include <memory>
#include <cmath>
#include <functional>
#include <vector>
#include "debug.h"
#include "cursor_smoothing.h"
#include "../../src/runtime_log.h"

/**
 * Structure d'événement souris enrichie
 */
struct MouseEvent {
    enum Type {
        NONE = 0,
        MOVE,                    // Mouvement du curseur
        LEFT_BUTTON_DOWN,        // Bouton gauche appuyé
        LEFT_BUTTON_UP,          // Bouton gauche relâché
        RIGHT_BUTTON_DOWN,       // Bouton droit appuyé
        RIGHT_BUTTON_UP,         // Bouton droit relâché
        MIDDLE_BUTTON_DOWN,      // Bouton molette appuyé
        MIDDLE_BUTTON_UP,        // Bouton molette relâché
        WHEEL_UP,                // Molette vers le haut
        WHEEL_DOWN               // Molette vers le bas
    };
    
    Type type{NONE};
    int x{0};
    int y{0};
    int wheelDelta{0};           // Delta de molette (positive = vers le haut)
    std::chrono::high_resolution_clock::time_point timestamp;
    
    MouseEvent() {
        timestamp = std::chrono::high_resolution_clock::now();
    }
};

/**
 * Gestionnaire de souris low-level avec thread indépendant
 */
class MouseInputV2 {
public:
    // Configuration
    struct Config {
        float smoothFactor = 0.85f;
        bool enableSmoothing = true;
        bool enableAcceleration = true;
        int maxQueueSize = 1024;      // Taille max de la queue d'événements
    };
    
    // Callback pour événements
    using EventCallback = std::function<void(const MouseEvent&)>;

private:
    // État du périphérique
    int fd{-1};
    std::string devicePath;
    
    // Position et boutons
    int currentX{0};
    int currentY{0};
    bool leftButtonPressed{false};
    bool rightButtonPressed{false};
    bool middleButtonPressed{false};
    
    // Dimensions d'écran
    int screenWidth{1024};
    int screenHeight{600};
    
    // Lissage du curseur
    CursorSmoothing cursorSmoothing_;
    Config config_;
    
    // Thread de polling indépendant
    std::unique_ptr<std::thread> pollingThread_;
    std::atomic<bool> running_{false};
    
    // Queue d'événements thread-safe
    std::queue<MouseEvent> eventQueue_;
    mutable std::mutex queueMutex_;
    
    // Callbacks
    std::vector<EventCallback> eventCallbacks_;
    mutable std::mutex callbacksMutex_;
    
    // État de lissage
    std::chrono::high_resolution_clock::time_point lastUpdateTime_;
    bool isInitialized_{false};
    
public:
    MouseInputV2(int screenWidth = 1024, int screenHeight = 600)
        : screenWidth(screenWidth), screenHeight(screenHeight),
          cursorSmoothing_(screenWidth, screenHeight) {
        cursorSmoothing_.setScreenDimensions(screenWidth, screenHeight);
    }
    
    ~MouseInputV2() {
        close();
    }
    
    /**
     * Initialiser la souris et démarrer le thread de polling
     */
    bool init(const std::string& deviceHint = "") {
        // Ouvrir le périphérique
        if (!openDevice(deviceHint)) {
            runtime_log::errorf("Failed to open mouse device");
            return false;
        }
        
        // Démarrer le thread de polling
        running_ = true;
        pollingThread_ = std::make_unique<std::thread>([this]() {
            this->pollingThreadMain();
        });
        
        isInitialized_ = true;
        lastUpdateTime_ = std::chrono::high_resolution_clock::now();
        
        return true;
    }
    
    /**
     * Fermer la souris et arrêter le thread
     */
    void close() {
        running_ = false;
        
        if (pollingThread_ && pollingThread_->joinable()) {
            pollingThread_->join();
        }
        
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    
    /**
     * Récupérer le prochain événement (non-bloquant)
     */
    bool pollEvent(MouseEvent& outEvent) {
        std::lock_guard<std::mutex> lock(queueMutex_);
        
        if (eventQueue_.empty()) {
            outEvent.type = MouseEvent::NONE;
            return false;
        }
        
        outEvent = eventQueue_.front();
        eventQueue_.pop();
        return true;
    }
    
    /**
     * Vider la queue d'événements
     */
    void flushEvents() {
        std::lock_guard<std::mutex> lock(queueMutex_);
        
        while (!eventQueue_.empty()) {
            eventQueue_.pop();
        }
    }
    
    /**
     * Enregistrer un callback d'événement
     */
    void registerEventCallback(EventCallback callback) {
        std::lock_guard<std::mutex> lock(callbacksMutex_);
        eventCallbacks_.push_back(callback);
    }
    
    /**
     * Obtenir la position lissée du curseur
     */
    void getCursorPosition(int& x, int& y) const {
        x = cursorSmoothing_.getX();
        y = cursorSmoothing_.getY();
    }
    
    /**
     * Obtenir la position X lissée
     */
    int getSmoothedX() const {
        return cursorSmoothing_.getX();
    }
    
    /**
     * Obtenir la position Y lissée
     */
    int getSmoothedY() const {
        return cursorSmoothing_.getY();
    }
    
    /**
     * Obtenir l'état des boutons
     */
    bool isLeftButtonPressed() const { return leftButtonPressed; }
    bool isRightButtonPressed() const { return rightButtonPressed; }
    bool isMiddleButtonPressed() const { return middleButtonPressed; }
    
    /**
     * Mettre à jour les dimensions d'écran
     */
    void setScreenDimensions(int width, int height) {
        screenWidth = width;
        screenHeight = height;
        cursorSmoothing_.setScreenDimensions(width, height);
    }
    
    /**
     * Initialiser la position du curseur (appelé avant init())
     * Permet de placer le curseur au centre ou à une position visible au démarrage
     */
    void setInitialCursorPosition(int x, int y) {
        currentX = std::max(0, std::min(x, screenWidth - 1));
        currentY = std::max(0, std::min(y, screenHeight - 1));
        cursorSmoothing_.reset(currentX, currentY);
    }
    
    /**
     * Obtenir/Modifier la configuration
     */
    Config& getConfig() { return config_; }
    const Config& getConfig() const { return config_; }
    
    /**
     * Obtenir l'état d'initialisation
     */
    bool isActive() const { return fd >= 0 && isInitialized_ && running_; }
    
    /**
     * Statistiques de debug
     */
    size_t getEventQueueSize() const {
        std::lock_guard<std::mutex> lock(queueMutex_);
        return eventQueue_.size();
    }

private:
    /**
     * Ouvrir le périphérique souris
     */
    bool openDevice(const std::string& deviceHint) {
        if (!deviceHint.empty()) {
            return openDeviceAt(deviceHint);
        }
        
        // Auto-détecter le périphérique souris
        DIR* dir = opendir("/dev/input");
        if (!dir) {
            runtime_log::warningf("Cannot open /dev/input");
            return false;
        }
        
        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            if (strncmp(entry->d_name, "event", 5) == 0) {
                std::string path = "/dev/input/" + std::string(entry->d_name);
                if (isMouseDevice(path)) {
                    closedir(dir);
                    return openDeviceAt(path);
                }
            }
        }
        
        closedir(dir);
        
        // Fallback: /dev/input/mice
        return openDeviceAt("/dev/input/mice");
    }
    
    /**
     * Vérifier si un périphérique est une souris
     */
    bool isMouseDevice(const std::string& path) {
        int testFd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (testFd < 0) return false;
        
        char name[256] = "Unknown";
        ioctl(testFd, EVIOCGNAME(sizeof(name)), name);
        std::string deviceName(name);
        
        for (char& c : deviceName) {
            c = tolower(c);
        }
        
        ::close(testFd);
        
        return deviceName.find("mouse") != std::string::npos ||
               deviceName.find("pointer") != std::string::npos ||
               deviceName.find("trackball") != std::string::npos ||
               deviceName.find("touchpad") != std::string::npos;
    }
    
    /**
     * Ouvrir le périphérique à un chemin spécifique
     */
    bool openDeviceAt(const std::string& path) {
        fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            return false;
        }
        
        devicePath = path;
        
        // Initialiser la position au centre
        currentX = screenWidth / 2;
        currentY = screenHeight / 2;
        cursorSmoothing_.reset(currentX, currentY);
        
        return true;
    }
    
    /**
     * Thread principal de polling des événements
     * S'exécute indépendamment du programme principal
     */
    void pollingThreadMain() {
        struct input_event ev;
        
        while (running_ && fd >= 0) {
            ssize_t n = read(fd, &ev, sizeof(ev));
            
            if (n != sizeof(ev)) {
                // Aucun événement disponible actuellement
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            
            // Calculer deltaTime
            auto now = std::chrono::high_resolution_clock::now();
            float deltaTime = std::chrono::duration<float>(now - lastUpdateTime_).count();
            lastUpdateTime_ = now;
            
            if (deltaTime > 0.1f) deltaTime = 0.016f;  // Limiter à 60 FPS
            
            MouseEvent event;
            event.timestamp = now;
            
            // Traiter les mouvements relatifs (REL_X, REL_Y)
            if (ev.type == EV_REL) {
                if (ev.code == REL_X) {
                    currentX += ev.value;
                    currentX = std::max(0, std::min(currentX, screenWidth - 1));
                    updateCursorSmoothing(deltaTime);
                    event.type = MouseEvent::MOVE;
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                } else if (ev.code == REL_Y) {
                    currentY += ev.value;
                    currentY = std::max(0, std::min(currentY, screenHeight - 1));
                    updateCursorSmoothing(deltaTime);
                    event.type = MouseEvent::MOVE;
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                } else if (ev.code == REL_WHEEL) {
                    // Molette
                    if (ev.value > 0) {
                        event.type = MouseEvent::WHEEL_UP;
                        event.wheelDelta = ev.value;
                    } else {
                        event.type = MouseEvent::WHEEL_DOWN;
                        event.wheelDelta = -ev.value;
                    }
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                } else if (ev.code == REL_HWHEEL) {
                    // Molette horizontale (optionnel, on peut l'ignorer ou l'utiliser)
                }
            }
            // Traiter les boutons
            else if (ev.type == EV_KEY) {
                // Bouton gauche
                if (ev.code == BTN_LEFT || ev.code == BTN_MOUSE) {
                    if (ev.value == 1) {  // Appuyé
                        leftButtonPressed = true;
                        event.type = MouseEvent::LEFT_BUTTON_DOWN;
                    } else {  // Relâché
                        leftButtonPressed = false;
                        event.type = MouseEvent::LEFT_BUTTON_UP;
                    }
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                }
                // Bouton droit
                else if (ev.code == BTN_RIGHT) {
                    if (ev.value == 1) {
                        rightButtonPressed = true;
                        event.type = MouseEvent::RIGHT_BUTTON_DOWN;
                    } else {
                        rightButtonPressed = false;
                        event.type = MouseEvent::RIGHT_BUTTON_UP;
                    }
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                }
                // Bouton molette
                else if (ev.code == BTN_MIDDLE) {
                    if (ev.value == 1) {
                        middleButtonPressed = true;
                        event.type = MouseEvent::MIDDLE_BUTTON_DOWN;
                    } else {
                        middleButtonPressed = false;
                        event.type = MouseEvent::MIDDLE_BUTTON_UP;
                    }
                    event.x = cursorSmoothing_.getX();
                    event.y = cursorSmoothing_.getY();
                    enqueueEvent(event);
                }
            }
        }
        
    }
    
    /**
     * Mettre à jour la position lissée du curseur
     */
    void updateCursorSmoothing(float deltaTime) {
        if (config_.enableSmoothing) {
            cursorSmoothing_.updatePosition(currentX, currentY, deltaTime);
        } else {
            cursorSmoothing_.reset(currentX, currentY);
        }
    }
    
    /**
     * Ajouter un événement à la queue (thread-safe)
     */
    void enqueueEvent(const MouseEvent& event) {
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            
            // Ne pas dépasser la taille max
            if (eventQueue_.size() >= static_cast<size_t>(config_.maxQueueSize)) {
                eventQueue_.pop();  // Supprimer le plus ancien
            }
            
            eventQueue_.push(event);
        }
        
        // Appeler les callbacks (thread-safe)
        {
            std::lock_guard<std::mutex> lock(callbacksMutex_);
            for (auto& callback : eventCallbacks_) {
                callback(event);
            }
        }
    }
};

#endif // MOUSE_INPUT_V2_H
