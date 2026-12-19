// Volume du système : Core Audio (Windows), mixeur ALSA (Linux), flux « musique » (Android)
#include "core/system_volume.h"

#include "core/audio_outputs.h"
#include "core/platform_paths.h"

#include "../core/platform.h"

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#if defined(__ANDROID__)
  #include "core/android_bridge.h"
#elif defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <endpointvolume.h>
  #include <mmdeviceapi.h>
#elif CDP_AUDIO_ALSA
  #include "core/pcm_output.h"
  #include <alsa/asoundlib.h>
#endif

namespace cdp {

SystemVolumeSync::SystemVolumeSync(Factory factory, std::chrono::milliseconds period, int startLevel)
    : thread_([this, factory = std::move(factory), period, startLevel] {
          run(factory, period, startLevel);
      }) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait(lock, [this] { return ready_; });
}

SystemVolumeSync::~SystemVolumeSync() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

ISystemVolume::State SystemVolumeSync::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void SystemVolumeSync::setLevel(int level) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.level = std::clamp(level, 0, 100);
        ++state_.revision;
        pending_ = state_.level;
    }
    wake_.notify_all();
}

void SystemVolumeSync::run(const Factory& factory, std::chrono::milliseconds period, int startLevel) {
    const std::unique_ptr<IVolumeBackend> backend = factory();
    int known = backend ? backend->read() : -1;   // dernière valeur rendue par le mixeur
    std::unique_lock<std::mutex> lock(mutex_);
    if (known >= 0) {
        state_ = {known, 1};
        if (startLevel >= 0) {
            state_.level = pending_ = startLevel;
            startLevel = -1;
        }
    }
    ready_ = true;
    wake_.notify_all();
    while (backend) {
        wake_.wait_for(lock, period, [this] { return stop_ || pending_ >= 0; });
        const int wanted = pending_;
        pending_ = -1;
        if (wanted < 0 && stop_) {
            break;
        }
        lock.unlock();
        if (wanted >= 0) {
            backend->write(wanted);
        }
        const int read = backend->read();
        lock.lock();
        if (read < 0 || pending_ >= 0) {
            continue;   // mixeur absent, ou nouveau réglage arrivé pendant la lecture
        }
        // Mixeur apparu après le démarrage (DAC USB) : il reçoit à son tour le niveau de départ
        if (startLevel >= 0) {
            state_.level = pending_ = startLevel;
            ++state_.revision;
            startLevel = -1;
            known = read;
            continue;
        }
        // Après un réglage, la relecture n'est que l'arrondi du mixeur
        if (wanted < 0 && read != known) {
            state_.level = read;
            ++state_.revision;
        }
        known = read;
    }
}

namespace {

#if defined(__ANDROID__)

class AndroidVolume : public IVolumeBackend {
public:
    int read() override { return android::mediaVolume(); }
    void write(int level) override { android::setMediaVolume(level); }
};

std::unique_ptr<IVolumeBackend> makeBackend() { return std::make_unique<AndroidVolume>(); }

#elif defined(_WIN32)

// Sortie par défaut du système, redemandée à chaque appel pour suivre ses changements
class WindowsVolume : public IVolumeBackend {
public:
    WindowsVolume() : com_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void**>(&enumerator_)))) {
            enumerator_ = nullptr;
        }
    }
    ~WindowsVolume() override {
        if (enumerator_) {
            enumerator_->Release();
        }
        if (com_) {
            CoUninitialize();
        }
    }

    int read() override {
        IAudioEndpointVolume* endpoint = open();
        if (!endpoint) {
            return -1;
        }
        float level = 0;
        const bool ok = SUCCEEDED(endpoint->GetMasterVolumeLevelScalar(&level));
        endpoint->Release();
        return ok ? static_cast<int>(std::lround(level * 100.0f)) : -1;
    }

    void write(int level) override {
        if (IAudioEndpointVolume* endpoint = open()) {
            endpoint->SetMasterVolumeLevelScalar(static_cast<float>(level) / 100.0f, nullptr);
            if (level > 0) {
                endpoint->SetMute(FALSE, nullptr);
            }
            endpoint->Release();
        }
    }

private:
    IAudioEndpointVolume* open() {
        if (!enumerator_) {
            return nullptr;
        }
        IMMDevice* device = nullptr;
        if (FAILED(enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
            return nullptr;
        }
        IAudioEndpointVolume* endpoint = nullptr;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&endpoint)))) {
            endpoint = nullptr;
        }
        device->Release();
        return endpoint;
    }

    const bool com_;
    IMMDeviceEnumerator* enumerator_{nullptr};
};

std::unique_ptr<IVolumeBackend> makeBackend() { return std::make_unique<WindowsVolume>(); }

#elif CDP_AUDIO_ALSA

// Mixeur de la sortie réellement utilisée : DAC USB reconnu, sortie choisie (BlueALSA) ou
// défaut du système (PulseAudio et PipeWire y exposent leur volume général)
class AlsaVolume : public IVolumeBackend {
public:
    ~AlsaVolume() override { close(); }

    int read() override {
        snd_mixer_elem_t* element = open();
        if (!element) {
            return -1;
        }
        long min = 0, max = 0, value = 0;
        if (useDecibels(element, min, max)) {
            if (snd_mixer_selem_get_playback_dB(element, SND_MIXER_SCHN_FRONT_LEFT, &value) < 0) {
                return -1;
            }
            const double floor = std::pow(10.0, (min - max) / 6000.0);
            const double mapped = std::pow(10.0, (value - max) / 6000.0);
            return percent((mapped - floor) / (1.0 - floor));
        }
        snd_mixer_selem_get_playback_volume_range(element, &min, &max);
        if (max <= min ||
            snd_mixer_selem_get_playback_volume(element, SND_MIXER_SCHN_FRONT_LEFT, &value) < 0) {
            return -1;
        }
        return percent(static_cast<double>(value - min) / static_cast<double>(max - min));
    }

    void write(int level) override {
        snd_mixer_elem_t* element = open();
        if (!element) {
            return;
        }
        const double x = level / 100.0;
        long min = 0, max = 0;
        if (useDecibels(element, min, max)) {
            const double floor = std::pow(10.0, (min - max) / 6000.0);
            const double mapped = x * (1.0 - floor) + floor;
            const long value = level <= 0 ? min : std::lround(6000.0 * std::log10(mapped)) + max;
            snd_mixer_selem_set_playback_dB_all(element, value, 0);
        } else {
            snd_mixer_selem_get_playback_volume_range(element, &min, &max);
            snd_mixer_selem_set_playback_volume_all(element,
                                                    min + std::lround(x * (max - min)));
        }
        if (level > 0 && snd_mixer_selem_has_playback_switch(element)) {
            snd_mixer_selem_set_playback_switch_all(element, 1);
        }
    }

private:
    static int percent(double x) {
        return std::clamp(static_cast<int>(std::lround(x * 100.0)), 0, 100);
    }

    // Échelle perceptive d'alsamixer, quand la carte annonce une large plage en décibels
    static bool useDecibels(snd_mixer_elem_t* element, long& min, long& max) {
        return snd_mixer_selem_get_playback_dB_range(element, &min, &max) >= 0 &&
               max - min > 2400;
    }

    static std::string mixerName() {
        std::string device = audioDeviceName();
        if (device.empty() || device == "default") {
            device = playbackDevices().front();
        }
        if (device.rfind("bluealsa", 0) == 0) {
            return device;
        }
        // Le mixeur est celui de la carte : « plughw:1,0 » donne « hw:1 »
        const std::string card = mixerCard(device);
        return card.empty() ? "default" : card;
    }

    snd_mixer_elem_t* open() {
        const std::string name = mixerName();
        if (mixer_ && (name != name_ || snd_mixer_handle_events(mixer_) < 0)) {
            close();
        }
        if (!mixer_) {
            // Sortie sans mixeur : nouvel essai toutes les 5 s, ALSA écrivant une erreur à chacun
            const auto now = std::chrono::steady_clock::now();
            if (name == failed_ && now < retryAt_) {
                return nullptr;
            }
            failed_ = name;
            retryAt_ = now + std::chrono::seconds(5);
            if (snd_mixer_open(&mixer_, 0) < 0) {
                mixer_ = nullptr;
                return nullptr;
            }
            if (snd_mixer_attach(mixer_, name.c_str()) < 0 ||
                snd_mixer_selem_register(mixer_, nullptr, nullptr) < 0 ||
                snd_mixer_load(mixer_) < 0) {
                close();
                return nullptr;
            }
            name_ = name;
            failed_.clear();
        }
        return find();
    }

    snd_mixer_elem_t* find() const {
        for (const char* wanted : {"Master", "PCM", "Digital", "Headphone", "Speaker"}) {
            for (snd_mixer_elem_t* e = snd_mixer_first_elem(mixer_); e; e = snd_mixer_elem_next(e)) {
                if (snd_mixer_selem_has_playback_volume(e) &&
                    std::strcmp(snd_mixer_selem_get_name(e), wanted) == 0) {
                    return e;
                }
            }
        }
        for (snd_mixer_elem_t* e = snd_mixer_first_elem(mixer_); e; e = snd_mixer_elem_next(e)) {
            if (snd_mixer_selem_has_playback_volume(e)) {
                return e;
            }
        }
        return nullptr;
    }

    void close() {
        if (mixer_) {
            snd_mixer_close(mixer_);
            mixer_ = nullptr;
        }
    }

    snd_mixer_t* mixer_{nullptr};
    std::string name_;
    std::string failed_;
    std::chrono::steady_clock::time_point retryAt_{};
};

std::unique_ptr<IVolumeBackend> makeBackend() { return std::make_unique<AlsaVolume>(); }

#else

std::unique_ptr<IVolumeBackend> makeBackend() { return nullptr; }

#endif

} // namespace

namespace {

int limitSetting{-1};                  // imposé par les essais
std::atomic<bool> limitExceeded{false};

// La sortie réellement utilisée est-elle une prise HDMI ?
bool hdmiOutput() {
#if CDP_AUDIO_ALSA
    std::string device = audioDeviceName();
    if (device.empty() || device == "default") {
        device = playbackDevices().front();
    }
    std::string name = device;
    if (name == "default") {
        // Défaut d'ALSA : la carte nommée par ALSA_CARD, sinon la première
        const char* wanted = std::getenv("ALSA_CARD");
        for (const SoundCard& card : listSoundCards()) {
            if (!wanted || card.id == wanted) {
                return classifyCard(card) == OutputKind::Hdmi;
            }
        }
        return false;
    }
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.find("hdmi") != std::string::npos;
#else
    return false;
#endif
}

bool remembering() {
    const char* setting = std::getenv("CDPLAT_IN3D_START_VOLUME");
    return setting && std::strcmp(setting, "memoire") == 0;
}

// Niveau commun aux appareils, relu du fichier à la première demande
struct Remembered {
    std::mutex mutex;
    int level{-1};
    unsigned revision{1};

    void load() {
        if (level < 0) {
            std::ifstream in(settingsDir() / "volume");
            int saved = 0;
            level = in >> saved ? std::clamp(saved, 0, 100) : 0;
        }
    }
};

Remembered& remembered() {
    static Remembered value;
    return value;
}

} // namespace

int startVolume() {
    if (remembering()) {
        Remembered& kept = remembered();
        std::lock_guard<std::mutex> lock(kept.mutex);
        kept.load();
        return std::min(kept.level, volumeLimit());
    }
    const char* setting = std::getenv("CDPLAT_IN3D_START_VOLUME");
    if (!setting || !*setting) {
        return -1;
    }
    char* end = nullptr;
    const long level = std::strtol(setting, &end, 10);
    return *end == '\0' && level >= 0 && level <= 100 ? static_cast<int>(level) : -1;
}

int volumeLimit() {
    if (limitSetting >= 0) {
        return limitSetting;
    }
    static const int limit = [] {
        const char* setting = std::getenv("CDPLAT_IN3D_HDMI_LIMIT");
        const int value = setting ? std::atoi(setting) : 0;
        return value > 0 && value < 100 && hdmiOutput() ? value : 100;
    }();
    return limit;
}

void setVolumeLimit(int limit) { limitSetting = limit; }

int limitVolume(int level) {
    const int limit = volumeLimit();
    if (level > limit && limit < 100) {
        limitExceeded = true;
    }
    return std::clamp(level, 0, limit);
}

bool takeVolumeWarning() { return limitExceeded.exchange(false); }

void rememberVolume(int level) {
    if (!remembering()) {
        return;
    }
    Remembered& kept = remembered();
    std::lock_guard<std::mutex> lock(kept.mutex);
    kept.load();
    level = std::clamp(level, 0, 100);
    if (level == kept.level) {
        return;
    }
    kept.level = level;
    ++kept.revision;
    // Remplacé d'un coup : une coupure de courant ne laisse pas un fichier tronqué
    std::error_code ec;
    const std::filesystem::path file = settingsDir() / "volume";
    const std::filesystem::path partial = settingsDir() / "volume.tmp";
    std::filesystem::create_directories(file.parent_path(), ec);
    {
        std::ofstream out(partial, std::ios::trunc);
        if (!(out << level << '\n') || !out.flush()) {
            return;
        }
    }
    std::filesystem::rename(partial, file, ec);
}

bool followRemembered(unsigned& seen, int& level) {
    if (!remembering()) {
        return false;
    }
    Remembered& kept = remembered();
    std::lock_guard<std::mutex> lock(kept.mutex);
    kept.load();
    if (kept.revision == seen) {
        return false;
    }
    seen = kept.revision;
    level = kept.level;
    return true;
}

std::shared_ptr<ISystemVolume> deviceVolume() {
    const char* setting = std::getenv("CDPLAT_IN3D_SYSTEM_VOLUME");
    if (setting && std::strcmp(setting, "0") == 0) {
        return nullptr;
    }
    // Référence faible : le fil s'arrête avec le dernier appareil, avant le déchargement du plugin
    static std::mutex mutex;
    static std::weak_ptr<ISystemVolume> shared;
    std::lock_guard<std::mutex> lock(mutex);
    std::shared_ptr<ISystemVolume> volume = shared.lock();
    if (!volume) {
        volume = std::make_shared<SystemVolumeSync>(&makeBackend, std::chrono::milliseconds(200),
                                                    startVolume());
        shared = volume;
    }
    return volume;
}

} // namespace cdp
