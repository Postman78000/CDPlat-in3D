#include "usb_setup.h"

#include "usb/cover/mb_search.h"
#include "usb/sources/contact_prompt.h"

#include "core/pcm_output.h"
#include "usb/sources/device_watcher.h"
#include "usb/sources/folder_tools.h"

namespace cdpusb {

namespace {

// Sortie du système, ouverte sur le périphérique choisi à cet instant (le bouton
// Bluetooth du lecteur de CD peut l'avoir changé depuis la création du moteur)
class SystemOutput : public cdp::IPcmOutput {
public:
    bool open(cdp::IPcmSource& source, std::string& error) override {
        std::string device = cdp::audioDeviceName();
        if (device.empty()) {
            device = "default";
        }
        inner_ = cdp::makeDevicePcmOutput(device);
        return inner_ && inner_->open(source, error);
    }
    void close() override {
        if (inner_) {
            inner_->close();
            inner_.reset();
        }
    }
    unsigned sampleRate() const override { return inner_ ? inner_->sampleRate() : cdp::kDefaultPcmRate; }
    unsigned latencyFrames() const override { return inner_ ? inner_->latencyFrames() : 0; }
    bool failed() const override { return inner_ && inner_->failed(); }
    std::string deviceName() const override { return inner_ ? inner_->deviceName() : "default"; }

private:
    std::unique_ptr<cdp::IPcmOutput> inner_;
};

} // namespace

std::unique_ptr<UsbRuntime> UsbRuntime::create(std::string& error, const std::string& decoderMessages) {
    std::unique_ptr<UsbRuntime> runtime(new UsbRuntime());
    runtime->store_ = Store::open(usbDatabaseFile(), error, usbLegacyDatabaseFile());
    if (!runtime->store_) {
        return nullptr;
    }
    LoadedSettings loaded = loadSettings(usbSettingsFile());
    // Adresse de contact : usb.json prime sur usb.conf, posé par l'installeur (EF-COV-10)
    const InstallerConf installer = loadInstallerConf(usbInstallerFile());
    if (loaded.settings.contact.empty()) {
        loaded.settings.contact = installer.contact;
    }
    if (!loaded.settings.contact.empty() && !validContact(loaded.settings.contact)) {
        // L'adresse n'est jamais écrite dans le journal
        loaded.warnings.push_back("adresse de contact invalide : pochettes en ligne désactivées");
    }
    runtime->warnings_ = loaded.warnings;
    EngineOptions options;
    options.replayGain.preampDb = loaded.settings.preampDb;
    options.replayGain.untaggedDb = loaded.settings.untaggedDb;
    parseReplayGainMode(loaded.settings.replayGain, options.replayGain.mode);
    options.volume = 50;
    runtime->engine_ = std::make_unique<AudioEngine>(
        std::make_unique<SystemOutput>(),
        std::make_unique<cdpaac::AacDecoderChain>(cdpaac::AacDecoderChain::system({}, {})), options);
    runtime->sources_ = std::make_unique<SourceManager>(makeDeviceWatcher(), makeFolderProbe(),
                                                        runtime->store_.get(), usbSettingsFile());
    runtime->picker_ = makeFolderPicker();
    runtime->services_.engine = runtime->engine_.get();
    runtime->services_.sources = runtime->sources_.get();
    runtime->services_.store = runtime->store_.get();
    runtime->services_.picker = runtime->picker_.get();
    runtime->services_.settings = loaded.settings;
    runtime->services_.settingsFile = usbSettingsFile();
    runtime->services_.systemVolume = cdp::deviceVolume();
    runtime->services_.decoderMessages = decoderMessages;
    // Pochettes en ligne : le vrai réseau, jamais depuis les tests (CDPLAT_IN3D_MUSICBRAINZ_SERVER)
    runtime->services_.coverHttp = makeCurlClient();
    runtime->services_.cover.version = CDP_VERSION;
    runtime->services_.cover.cacheDir = usbCoverCacheDir();
    runtime->services_.contactAsked = installer.found;
#if defined(__ANDROID__)
    // Pas d'installeur : l'adresse est demandée à la première mise en marche (EF-COV-10)
    runtime->services_.contactPrompt = makeContactPrompt();
#endif
    return runtime;
}

void UsbRuntime::start(UsbHooks hooks) {
    // Les clés présentes sont connues avant que le contrôleur ne choisisse celle du démarrage
    sources_->start();
    controller_ = std::make_unique<UsbController>(services_, std::move(hooks));
    UsbController* controller = controller_.get();
    sources_->setPrepareRemoval([controller](const UsbKey& key) { controller->prepareRemoval(key); });
}

UsbRuntime::~UsbRuntime() {
    // Le contrôleur d'abord (il enregistre la reprise), puis la surveillance, puis le moteur
    controller_.reset();
    if (sources_) {
        sources_->stop();
    }
    sources_.reset();
    engine_.reset();
    store_.reset();
}

} // namespace cdpusb
