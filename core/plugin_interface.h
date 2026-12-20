#ifndef PLUGIN_INTERFACE_H
#define PLUGIN_INTERFACE_H

#include <array>
#include <functional>
#include <string>
#include <vector>
#include <memory>

// Forward declarations
struct AudioStream;
class SpectrumLCDAdapter;

// Bluetooth device structure
struct BluetoothDeviceInfo {
    std::string name;
    std::string address;
    bool paired;
    bool connected;
};

// Player events
struct PlayerEvent {
    enum Type {
        TRACK_CHANGED,
        PLAY_STATE_CHANGED,
        CD_INSERTED,
        CD_EJECTED,
        PLAYER_ERROR,
        CD_METADATA,              // MusicBrainz metadata available
        BLUETOOTH_DEVICE_LIST,     // List of Bluetooth devices available
        BLUETOOTH_CONNECTED,       // Bluetooth device connected
        BLUETOOTH_DISCONNECTED,    // Bluetooth device disconnected
        REMOTE_COMMAND,            // Remote-origin command received by engine
        IR_LEARNING,               // IR remote learning step event
        CD_LOOKUP_STATUS,          // État de la recherche MusicBrainz (intValue)
        VOLUME_CHANGED             // Volume (intValue, 0 à 100) et muet (boolValue), par la télécommande
    };

    // Valeurs de intValue pour CD_LOOKUP_STATUS
    enum LookupStatus {
        LOOKUP_NONE = 0,
        LOOKUP_SEARCHING,          // première requête en cours
        LOOKUP_UNREACHABLE,        // service injoignable ; la recherche continue
        LOOKUP_UNKNOWN_DISC,       // disque absent de MusicBrainz
        LOOKUP_REJECTED,           // requête refusée par le service
        // Le disque est là, mais le lecteur n'a pas pu l'ouvrir
        LOOKUP_DRIVE_DENIED,       // accès refusé par le système
        LOOKUP_DRIVE_REMOTE,       // accès refusé en session Bureau à distance
        LOOKUP_DRIVE_UNREADABLE    // disque illisible, ou pas encore prêt
    };
    
    Type type;
    int intValue;
    bool boolValue;
    std::string stringValue;
    std::string discId{};              // CDDB discid for CD identification (CD_INSERTED event)
    int trackCount{0};                 // Number of tracks on CD (CD_INSERTED event)
    std::vector<int> trackDurations{}; // Per-track duration (seconds)
    int currentTime{0};                // Current playback time in seconds (for TRACK_CHANGED/PLAY_STATE_CHANGED)
    
    // MusicBrainz metadata (CD_METADATA event)
    std::string mbDiscId{};            // MusicBrainz Disc ID
    std::string releaseId{};           // MusicBrainz Release ID (for cover art)
    std::string artist{};              // Artist name
    std::string album{};               // Album title
    std::vector<std::string> trackTitles{}; // Track titles
    
    // Bluetooth devices (BLUETOOTH_DEVICE_LIST event)
    std::vector<BluetoothDeviceInfo> bluetoothDevices{};
    char commandChar{'\0'};           // Command key for REMOTE_COMMAND
    int errorDomain{0};               // PLAYER_ERROR : 0 = générique, 1 = Bluetooth
    int volumeStep{0};                // VOLUME_CHANGED : pas demandé, 0 pour le muet

    // IR_LEARNING fields
    int irLearningStage{0};           // IRLearningStage cast to int
    std::string irButtonName{};        // Button name to learn
    int irStepIndex{0};               // Current step index
    int irTotalSteps{0};              // Total steps
};

// Player engine interface - core CD player functionality
class IPlayerEngine {
public:
    virtual ~IPlayerEngine() = default;
    
    // Player control
    virtual void executeCommand(char cmd) = 0;
    
    // Mise en veille (appareil éteint) : le disque est libéré et le lecteur n'est
    // plus surveillé. La commande 'd' relance la détection
    virtual void enterStandby() {}

    // Ferme le périphérique audio après la mise en veille, pour qu'un autre
    // appareil puisse l'ouvrir ; il est rouvert à la prochaine lecture
    virtual void releaseAudio() {}

    // Volume du lecteur (0 à 100) et muet ; par défaut, sans effet. Le gain est
    // appliqué à la sortie ; le spectre reste avant gain
    virtual void setVolume(int volume) { (void)volume; }
    virtual void setMuted(bool muted) { (void)muted; }
    virtual int volume() const { return 100; }
    virtual bool isMuted() const { return false; }

    // Égaliseur du lecteur de CD : gains en dB, un par bande (core/equalizer.h). Le moteur est
    // dans le programme et la fenêtre dans le plugin : chacun a sa copie des réglages
    virtual void setEqualizer(const float* gains, int count, bool enabled) {
        (void)gains;
        (void)count;
        (void)enabled;
    }

    // Lecture aléatoire et répétition du disque ; par défaut, sans effet
    virtual void setPlayModes(bool shuffle, bool repeat) {
        (void)shuffle;
        (void)repeat;
    }

    // Player state
    virtual bool isCDInitialized() const = 0;
    virtual bool isPlaying() const = 0;
    virtual bool isPaused() const = 0;
    virtual int getCurrentTrack() const = 0;
    
    // Event callback
    virtual void setEventCallback(std::function<void(const PlayerEvent&)> callback) = 0;
    
    // Spectrum analyzer access (for LCD equalizer display)
    virtual SpectrumLCDAdapter* getSpectrumAdapter() = 0;
    
    // Replace spectrum adapter with custom configuration
    virtual void setSpectrumAdapter(SpectrumLCDAdapter* adapter) = 0;

    // IR learning controls (optional for implementations)
    virtual void startIrLearning() {}
    virtual void cancelIrLearning() {}
    virtual void commitIrLearning() {}
    // Un capteur infrarouge (USB, ou GPIO sur Raspberry) est détecté en ce moment
    virtual bool irSensorPresent() const { return false; }

    // Sélection d'un appareil de la dernière liste Bluetooth. À préférer aux
    // commandes 'A'..'Z', dont certaines lettres ont un autre sens.
    virtual void selectBluetoothDevice(int index) {
        executeCommand(static_cast<char>('A' + index));
    }

    // Spectre sans dépendre de SpectrumLCDAdapter
    virtual void configureSpectrum(int bands, bool stereo, int maxLevel) {
        (void)bands;
        (void)stereo;
        (void)maxLevel;
    }
    virtual std::vector<int> getSpectrumLevels() { return {}; }
    // Niveaux gauche et droit envoyés à la sortie, en dBFS (-120 : silence)
    virtual std::array<double, 2> getOutputLevels() { return {-120.0, -120.0}; }

    // Capacités compilées dans le moteur (champ de bits Capability)
    enum Capability : unsigned {
        CAP_BLUETOOTH = 1u,
        CAP_IR = 2u,
        CAP_CD = 4u,
        CAP_AUDIO = 8u
    };
    virtual unsigned capabilities() const { return 0; }
};

// Interface plugin - handles user interface
class IInterfacePlugin {
public:
    virtual ~IInterfacePlugin() = default;
    
    // Plugin lifecyclecd 
    virtual bool initialize(IPlayerEngine* engine) = 0;
    virtual void shutdown() = 0;
    
    // Main loop - called every frame
    virtual void update(float deltaTime) = 0;
    
    // Check if plugin should continue running
    virtual bool isRunning() const = 0;
    
    // Plugin info
    virtual const char* getName() const = 0;
    virtual const char* getVersion() const = 0;

    // Interface qui doit occuper le thread principal (boucle graphique) :
    // l'hôte appelle alors update() depuis un autre thread
    virtual bool wantsMainThread() const { return false; }
    virtual int runMainThread() { return 0; }   // bloquant jusqu'à la fermeture
    virtual void requestStop() {}               // appelable depuis tout thread
};

// Plugin factory functions (must be implemented by each plugin)
extern "C" {
    typedef IInterfacePlugin* (*CreatePluginFunc)();
    typedef void (*DestroyPluginFunc)(IInterfacePlugin*);
    // Facultatif (« pluginExitCode ») : code de retour après un initialize() en échec
    typedef int (*PluginExitCodeFunc)();
    // Rendu par « pluginExitCode » après la fermeture : le programme doit être relancé
    constexpr int kPluginRestartCode = 75;
}

// Macros to simplify plugin creation
#if defined(_WIN32)
#define CDP_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define CDP_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
#define PLUGIN_EXPORT CDP_PLUGIN_EXPORT

#define DECLARE_PLUGIN(PluginClass) \
    PLUGIN_EXPORT IInterfacePlugin* createPlugin() { \
        return new PluginClass(); \
    } \
    PLUGIN_EXPORT void destroyPlugin(IInterfacePlugin* plugin) { \
        delete plugin; \
    }

#endif // PLUGIN_INTERFACE_H
