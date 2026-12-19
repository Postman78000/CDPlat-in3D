#pragma once

// Seule source de vérité de l'écran du lecteur USB : états des touches, navigation,
// choix de la source, reprise, minuteries, volume et erreurs. Ses commandes sont les
// mêmes pour la 3D et la 2D. Sans fenêtre : testable seule, avec un moteur audio
// sans périphérique

#include "core/equalizer.h"
#include "core/system_volume.h"
#include "plugins/common/ui_pack/delays.h"
#include "album_art.h"
#include "local_cover.h"
#include "usb_input.h"
#include "usb_view.h"
#include "usb/audio/audio_engine.h"
#include "usb/library/library_index.h"
#include "usb/library/scanner.h"
#include "usb/playback/play_queue.h"
#include "usb/cover/cover_enricher.h"
#include "usb/cover/cover_service.h"
#include "usb/settings/usb_settings.h"
#include "usb/sources/contact_prompt.h"
#include "usb/sources/folder_picker.h"
#include "usb/sources/source_manager.h"
#include "usb/store/store.h"
#include "plugins/common/bluetooth/bluetooth_picker.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cdpusb {

struct UsbHooks {
    std::function<void(const std::string&)> switchTo;   // « cd » ou « radio »
    std::function<void()> quit;                         // Ctrl+Q
    std::function<void()> wake;                         // réveille l'hôte, depuis tout fil
    std::function<void(bool)> powerChanged;
};

// Collaborateurs, qui doivent survivre au contrôleur
struct UsbServices {
    AudioEngine* engine{nullptr};
    SourceManager* sources{nullptr};
    Store* store{nullptr};
    IFolderPicker* picker{nullptr};            // peut être nul
    UsbSettings settings;
    std::filesystem::path settingsFile;        // vide : réglages non enregistrés
    std::string decoderMessages;               // messages_decodeurs.json ; vide : textes intégrés
    bool keyboard{true};                       // saisie du nom d'une clé possible (P16)
    // Pochettes en ligne (§7) : sans client HTTP, seuls le cache et les images locales servent
    std::shared_ptr<IHttpClient> coverHttp;
    CoverServiceOptions cover;                 // `contact` vide : celui de `settings`
    bool askContactOnScreen{true};             // sans boîte du système : saisie au clavier de l'écran quand l'adresse manque
    bool contactAsked{true};                   // l'installeur a demandé l'adresse : pas de popup (EF-COV-10)
    std::shared_ptr<IContactPrompt> contactPrompt;   // saisie de l'adresse à la première mise en marche ; peut être nul
    std::shared_ptr<cdp::ISystemVolume> systemVolume;  // volume de l'appareil physique ; nul : volume propre au lecteur
    bool autoEqualizer{false};                 // égaliseur choisi d'après le genre de l'album (interface 3D)
};

class UsbController {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    UsbController(UsbServices services, UsbHooks hooks);
    ~UsbController();

    // Appelable depuis n'importe quel fil
    void enqueueInput(const UsbInput& input);

    // Les appels suivants viennent tous du même fil
    void tick(TimePoint now);
    void powerOn(bool resume = true);
    // Demande l'adresse de contact quand rien ne l'a donnée (Android) ; sans effet ailleurs
    void askContactIfNeeded();
    void powerOff();
    bool isOn() const { return power_; }
    // Enregistre la reprise sans attendre
    void flush();
    const UsbView& view() const { return view_; }
    bool quitRequested() const { return quit_; }
    // Éjection demandée par le système (fil de surveillance) : arrête la lecture et
    // ferme tous les fichiers de la clé avant de rendre la main (EF-SRC-12)
    void prepareRemoval(const UsbKey& key);

    // Durées (EF-PLY-03, 12 ; EF-VOL-01 ; EF-UI-05)
    // Spectre : 14 colonnes de 12 rangées, comme la mise en page de la façade
    static constexpr int kSpectrumBands = 14;
    static constexpr int kSpectrumRows = 12;
    static constexpr double kResumeRewind = 2.0;    // EF-PLY-13
    static constexpr int kNavWindow = 5;
    static constexpr int kCarouselArtSide = 256;   // côté chargé pour le carrousel (EF-COV-14)
    static constexpr int kCarouselArtSide2 = 4;    // pochettes visibles de chaque côté du centre

private:
    struct NavEntry {
        enum class Kind { All, Artist, Album, Track, Folder, File, Parent } kind{Kind::All};
        std::string text;
        std::string value;      // nom d'artiste, clé d'album, dossier ou chemin de piste
    };
    enum class NavMode { Artists, Folders };
    struct Navigation {
        bool active{false};
        NavMode mode{NavMode::Artists};
        int level{0};                   // artistes : 0 artistes, 1 albums, 2 pistes
        std::string artist;
        std::string albumKey;
        std::string folder;             // dossiers : dossier courant, relatif
        std::vector<NavEntry> entries;
        int selected{0};
        std::vector<int> history;       // sélections des niveaux supérieurs
        std::string typed;
        TimePoint typedAt{};
    };

    struct Pending {                    // résultat du sélecteur de dossier
        bool running{false};
        std::atomic<bool> done{false};  // écrit en dernier par le fil du sélecteur
        std::optional<std::filesystem::path> folder;
        SourceManager::AddResult result{SourceManager::AddResult::NotFound};
        UsbKey key;
    };

    void handle(const UsbInput& input);
    void pointerDown(const std::string& target);
    void pointerUp(const std::string& target, int row = 0);
    void key(const UsbInput& input);
    void command(const std::string& name);
    void activate(const std::string& target, int row = 0);
    void lcdClick(int row);

    // Sources et clé insérée
    void handleSourceEvent(const SourceEvent& event);
    void insertKey(const UsbKey& key);
    void ejectKey();
    void startScan();
    void refreshSnapshot(bool force);
    void openSourceList();
    void manageKeys();
    void chooseSource();
    void addFolderFromPicker();
    void finishPicker();

    // Lecture
    void playPause();
    void stopPlayback();
    void startPlayback(ScopeKind kind, const std::string& value, const std::string& startPath,
                       double seconds, const ResumeState* restore = nullptr);
    void applyModes();
    void cycleShuffle();
    void cycleRepeat();
    void cycleReplayGain();
    void handleEngineEvent(const EngineEvent& event);
    void saveResume(bool withPosition = true);
    void showError(const std::string& title, const std::string& detail);
    void acceptResume();

    // Navigation
    void openNavigation();
    // Choix d'une portée dans la navigation : la file est chargée et le lecteur se place sur sa
    // première piste, sans démarrer ; la lecture, lancée par l'utilisateur, suit la file
    void cuePlayback(ScopeKind kind, const std::string& value);
    bool sourceAccessible() const;
    void folderButton();
    void openCurrentFolder();
    void carouselAtFolder(const std::string& folder);
    void closeNavigation();
    void navRebuild();
    void navMove(int delta);
    void navEnter();
    void navUp();
    void navType(char letter);
    void fillRoot();

    // Volume
    void setVolume(int volume, bool show = true);
    void followSystemVolume();        // réglage fait en dehors du programme
    void applyAlbumEqualizer(size_t index);   // album de la piste qui commence
    void keepAlbumEqualizerEdit();    // retouche de l'utilisateur, mémorisée pour l'album
    void endAlbumEqualizer();
    void toggleMute();
    void buildView();

    std::filesystem::path absolute(const std::string& relPath) const;
    const ResolvedTrack* trackAt(const std::string& relPath) const;
    ReplayGainMode replayGainMode() const;
    static std::string replayGainWord(ReplayGainMode mode);

    UsbServices services_;
    UsbHooks hooks_;
    AudioEngine& engine_;
    TimePoint now_{};
    bool quit_{false};
    bool power_{false};

    std::mutex queueMutex_;
    std::deque<UsbInput> inputs_;

    // Touches
    std::string pressed_;
    TimePoint pressedAt_{};
    bool longHandled_{false};
    bool managingKeys_{false};      // liste des clés ouverte pour renommer ou retirer
    bool scrubbing_{false};

    // Clé insérée
    std::optional<UsbKey> key_;
    LibraryIndex index_;
    std::unique_ptr<LibraryScanner> scanner_;
    std::shared_ptr<const LibrarySnapshot> snapshot_;
    std::unordered_map<std::string, const ResolvedTrack*> byPath_;
    std::atomic<bool> indexDirty_{false};
    TimePoint lastRefresh_{};
    size_t lastIndexSize_{0};
    std::atomic<bool> scanning_{false};
    std::atomic<size_t> scanFiles_{0};
    double totalSeconds_{0};
    std::optional<ResumeState> savedResume_;
    TimePoint resumeUntil_{};
    std::string firstDir_;

    // Lecture
    PlayQueue queue_;
    ScopeKind scopeKind_{ScopeKind::Key};
    std::string scopeValue_;
    std::vector<QueueItem> scopeItems_;     // portée, dans l'ordre naturel
    std::vector<QueueItem> engineItems_;    // file donnée au moteur, dans l'ordre de lecture
    std::ptrdiff_t queueOffset_{0};
    bool orderDirty_{true};
    int shuffle_{0};
    int repeat_{0};
    ReplayGainMode replayGain_{ReplayGainMode::Auto};
    size_t currentIndex_{0};
    bool playing_{false};            // une lecture est engagée sur la clé
    TimePoint lastSave_{};

    // Spectre du son entendu et pochette de l'album en cours
    std::vector<int> spectrum_;
    TimePoint spectrumAt_{};
    CoverLoader coverLoader_;
    std::shared_ptr<const CoverImage> cover_;
    uint64_t coverRevision_{0};
    std::string coverAlbum_;               // album de la dernière demande ; vide : aucune
    void updateCover(bool active, size_t index);
    // Pochettes en ligne : demande, résultats, voisins de la navigation (EF-COV-08)
    void sendOnlineCover();
    void drainOnlineCovers();
    void prefetchNeighbourCovers();
    CoverAlbum coverAlbumOf(const AlbumEntry& entry) const;
    std::optional<CoverAlbum> coverAlbumFor(const std::string& albumKey, const std::string& firstTrack) const;
    std::unique_ptr<CoverService> coverService_;
    // Enrichissement de toute la bibliothèque en tâche de fond (issue #24) : chaque album de
    // la clé devient une tâche persistante ; les demandes de rang 2 attendent dans
    // `backgroundOut_` que le fil du contrôleur les confie au service
    void enrichSnapshot();
    void sendBackground();
    std::unique_ptr<AsyncEnricher> enricher_;
    std::mutex backgroundMutex_;
    std::vector<CoverAlbum> backgroundOut_;
    std::unordered_set<std::string> enrichedAlbums_;   // albums de la clé déjà confiés
    TimePoint enrichRetryAt_{};
    std::mutex onlineMutex_;
    std::vector<CoverResult> onlineResults_;
    std::optional<CoverAlbum> onlineRequest_;   // album en cours, à demander si aucune image locale
    bool coverSettled_{false};                  // l'album en cours a sa pochette
    std::string neighbourKey_;
    bool contactNoticeShown_{false};            // « ADRESSE REQUISE » : une seule fois
    void openContactInput();
    void contactInputKey(const std::string& name);
    void finishContactInput(bool accept);
    void applyContact(const std::string& address);
    // Saisie de l'adresse dans une boîte du système, sur un fil : le résultat est repris par tick()
    struct ContactPending {
        std::atomic<bool> done{false};
        std::string address;
    };
    void askContact();
    void finishContact();
    void makeCoverService();
    std::shared_ptr<ContactPending> contactPending_;
    std::thread contactThread_;
    bool contactTried_{false};
    int queueScroll_{0};                        // défilement de la liste des pistes suivantes
    size_t queueScrollTrack_{static_cast<size_t>(-1)};
    struct ContactInput {
        bool active{false};
        bool refused{false};
        std::string text;
    };
    ContactInput contactInput_;              // saisie de l'adresse au clavier de l'écran, sans boîte du système
    bool contactPopup_{false};               // le popup ouvert est celui de l'adresse de contact

    // Sous-menu d'une clé virtuelle (fenêtre de configuration), saisie du nom, popup AAC
    struct KeyMenu {
        bool open{false};
        std::vector<std::string> entries;
        int selected{0};
        std::string keyId;
        std::string label;
    };
    KeyMenu keyMenu_;
    struct Rename {
        bool active{false};
        std::string keyId;
        std::string text;
    };
    Rename rename_;
    bool longMenu_{false};
    bool helpOpen_{false};
    bool helpShown_{false};                // une fois par mise en marche
    std::vector<std::string> helpLines_;
    static constexpr size_t kMaxNameChars = 30;
    bool selectedIsVirtualKey() const;
    void openKeyMenu();
    void chooseMenuEntry();
    void finishRename(bool accept);
    void renameInput(const std::string& name);
    void showDecoderHelp();

    // Carrousel des pochettes (issue #25) : tous les albums de la clé, dans l'ordre de la
    // navigation ; les pochettes visibles sont chargées hors du fil de rendu
    struct Carousel {
        bool open{false};
        std::vector<uint32_t> albums;   // indices dans snapshot_->albums
        int position{0};
        std::string centerKey;          // album central : gardé quand la liste grandit
    };
    struct AlbumArt {
        enum class State { Wanted, Loading, Found, Missing } state{State::Wanted};
        std::shared_ptr<const CoverImage> image;
        uint64_t revision{0};
    };
    bool openCarousel();     // false : aucun album
    void closeCarousel();
    void carouselRebuild();
    void carouselMove(int delta);
    void carouselEnter();
    void carouselType(char letter);
    bool carouselCommand(const std::string& name);
    void updateCarouselArt();
    void fillCarouselView(UsbView& v) const;
    const AlbumEntry* carouselAlbum(int position) const;
    Carousel carousel_;
    std::unordered_map<std::string, AlbumArt> albumArt_;   // par clé d'album
    std::unique_ptr<AlbumArtLoader> artLoader_;
    uint64_t artRevision_{0};
    std::string carouselRequests_;    // albums déjà demandés au service, autour du centre

    // Écrans
    Navigation nav_;
    bool cued_{false};          // file chargée, arrêtée sur sa première piste
    bool offerNavigation_{false};   // liste des artistes à proposer dès que l'index est prêt
    bool sourceList_{false};
    std::vector<SourceEntryView> sourceEntries_;
    std::vector<UsbKey> sourceKeys_;
    int sourceSelected_{0};
    TimePoint interactionAt_{};
    std::string errorTitle_, errorDetail_;
    TimePoint errorUntil_{};
    int volume_{50};
    bool muted_{false};
    cdpbt::BluetoothPicker bluetooth_;
    TimePoint volumeUntil_{};
    cdp::VolumeLink systemVolume_;
    std::string eqAlbum_;             // album dont la courbe est choisie ; vide : aucun
    std::shared_ptr<Pending> pending_;
    std::thread pickerThread_;

    UsbView view_;
};

} // namespace cdpusb
