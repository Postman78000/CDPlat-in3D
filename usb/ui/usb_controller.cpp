#include "plugins/common/ui_pack/delays.h"
#include "usb_controller.h"
#include "plugins/common/ui_pack/key_bindings.h"

#include "core/platform_paths.h"
#include "plugins/common/aac/decoder_help.h"
#include "usb/cover/mb_search.h"
#include "plugins/common/online/cover_index.h"
#include "usb/messages/messages.h"
#include "usb/audio/track_source.h"
#include "usb/library/metadata_resolver.h"
#include "usb/library/text.h"
#include "usb/ui/genre_style.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace cdpusb {

namespace fs = std::filesystem;
namespace {

std::string allKey() { return message("navigation.toute_la_cle"); }
std::string allArtist() { return message("navigation.tout_l_artiste"); }
std::string allFolder() { return message("navigation.tout_le_dossier"); }

std::string upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string joinPath(const std::string& folder, const std::string& name) {
    return folder.empty() ? name : folder + "/" + name;
}

std::string parentOf(const std::string& folder) {
    const size_t slash = folder.rfind('/');
    return slash == std::string::npos ? std::string() : folder.substr(0, slash);
}

} // namespace

UsbController::UsbController(UsbServices services, UsbHooks hooks)
    : services_(std::move(services)), hooks_(std::move(hooks)), engine_(*services_.engine) {
    parseReplayGainMode(services_.settings.replayGain, replayGain_);
    if (services_.store) {
        const std::string saved = services_.store->meta("volume");
        if (!saved.empty()) {
            volume_ = std::clamp(std::atoi(saved.c_str()), 0, 100);
        }
    }
    // Le volume de l'appareil prime sur ceux qui ont été enregistrés
    systemVolume_ = cdp::VolumeLink(services_.systemVolume);
    if (!systemVolume_.follow(volume_) && cdp::startVolume() >= 0) {
        volume_ = cdp::startVolume();
    }
    volume_ = std::min(volume_, cdp::volumeLimit());
    engine_.setVolume(systemVolume_.gain(volume_));
    scanner_ = std::make_unique<LibraryScanner>(services_.store);
    ReplayGainSettings gain;
    gain.mode = replayGain_;
    gain.preampDb = services_.settings.preampDb;
    gain.untaggedDb = services_.settings.untaggedDb;
    engine_.setReplayGain(gain);
    if (services_.store) {
        enricher_ = std::make_unique<AsyncEnricher>(services_.store, [this](std::vector<CoverAlbum> albums) {
            {
                std::lock_guard<std::mutex> lock(backgroundMutex_);
                backgroundOut_.insert(backgroundOut_.end(), std::make_move_iterator(albums.begin()),
                                      std::make_move_iterator(albums.end()));
            }
            if (hooks_.wake) {
                hooks_.wake();
            }
        });
    }
    makeCoverService();
    artLoader_ = std::make_unique<AlbumArtLoader>(
        services_.cover.cacheDir.empty() ? cdp::coverDir() : services_.cover.cacheDir, kCarouselArtSide);
    // Les clés présentes au démarrage : seule la dernière utilisée est insérée (EF-SRC-03)
    if (services_.sources && services_.store) {
        if (const auto startup = services_.sources->startupKey(services_.store->lastKey())) {
            key_ = *startup;
        }
    }
    buildView();
}

// Pochettes en ligne : un service par contrôleur ; les résultats attendent la tâche suivante
void UsbController::makeCoverService() {
    coverService_.reset();      // son fil appelle des membres du contrôleur
    if (!services_.coverHttp) {
        return;
    }
    CoverServiceOptions options = services_.cover;
    if (options.contact.empty()) {
        options.contact = services_.settings.contact;
    }
    coverService_ = std::make_unique<CoverService>(
        services_.store, services_.coverHttp, std::move(options), [this](CoverResult result) {
            {
                std::lock_guard<std::mutex> lock(onlineMutex_);
                onlineResults_.push_back(std::move(result));
            }
            if (hooks_.wake) {
                hooks_.wake();
            }
        });
    // Le nouveau service ne connaît aucune demande : les tâches à faire repartent (reprise au
    // démarrage, ou après la saisie de l'adresse de contact)
    if (enricher_) {
        {
            std::lock_guard<std::mutex> lock(backgroundMutex_);
            backgroundOut_.clear();
        }
        enrichedAlbums_.clear();
        enricher_->restart();
        enrichSnapshot();
    }
}

// Albums de la clé pas encore confiés à l'enrichissement : ils deviennent des tâches. Une clé
// nouvelle s'ajoute ainsi à la file en cours, sans l'interrompre
void UsbController::enrichSnapshot() {
    if (!enricher_ || !snapshot_ || !coverService_) {
        return;
    }
    std::vector<CoverAlbum> albums;
    for (const AlbumEntry& entry : snapshot_->albums) {
        if (enrichedAlbums_.insert(entry.key).second) {
            albums.push_back(coverAlbumOf(entry));
        }
    }
    if (!albums.empty()) {
        enricher_->add(std::move(albums));
    }
}

void UsbController::sendBackground() {
    std::vector<CoverAlbum> albums;
    {
        std::lock_guard<std::mutex> lock(backgroundMutex_);
        albums.swap(backgroundOut_);
    }
    if (!albums.empty() && coverService_) {
        coverService_->requestBackground(albums);
    }
    // Réseau revenu ? Une nouvelle passe toutes les 10 minutes reprend les tâches restées à faire
    if (enricher_ && now_ >= enrichRetryAt_) {
        if (enrichRetryAt_ != TimePoint{}) {
            enricher_->retryTransient();
        }
        enrichRetryAt_ = now_ + std::chrono::minutes(10);
    }
}

UsbController::~UsbController() {
    coverService_.reset();      // avant tout le reste : son fil appelle des membres du contrôleur
    enricher_.reset();
    if (contactThread_.joinable()) {
        contactThread_.detach();   // la boîte de saisie peut rester ouverte : le fil ne touche à rien d'autre
    }
    if (pickerThread_.joinable()) {
        pickerThread_.join();
    }
    endAlbumEqualizer();
    flush();
    if (scanner_) {
        scanner_->stop();
    }
}

void UsbController::enqueueInput(const UsbInput& input) {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        inputs_.push_back(input);
    }
    if (hooks_.wake) {
        hooks_.wake();
    }
}

fs::path UsbController::absolute(const std::string& relPath) const {
    return key_ ? key_->root / cdp::pathFromUtf8(relPath) : cdp::pathFromUtf8(relPath);
}

const ResolvedTrack* UsbController::trackAt(const std::string& relPath) const {
    const auto found = byPath_.find(relPath);
    return found == byPath_.end() ? nullptr : found->second;
}

ReplayGainMode UsbController::replayGainMode() const {
    return replayGain_;
}

std::string UsbController::replayGainWord(ReplayGainMode mode) {
    switch (mode) {
        case ReplayGainMode::Auto: return message("replaygain.auto");
        case ReplayGainMode::Track: return message("replaygain.piste");
        case ReplayGainMode::Album: return message("replaygain.album");
        case ReplayGainMode::Off: return message("replaygain.arret");
    }
    return "";
}

// ---------------------------------------------------------------- marche et veille

void UsbController::powerOn(bool resume) {
    if (power_) {
        return;
    }
    power_ = true;
    helpShown_ = false;
    engine_.activate();
    // Le programme n'a pas demandé l'adresse de contact à l'installation et aucune n'est
    // réglée : un popup l'explique, la première fois seulement (EF-COV-10)
    if (services_.contactPrompt) {
        askContactIfNeeded();
    } else if (services_.askContactOnScreen && services_.coverHttp && !contactTried_ && !validContact(services_.settings.contact)) {
        // Pas de boîte du système (Linux, Windows, Raspberry) : l'adresse se saisit sur l'écran,
        // une fois par lancement tant qu'elle manque ou que la saisie est remise à plus tard
        contactTried_ = true;
        openContactInput();
    }
    interactionAt_ = now_;
    if (key_) {
        insertKey(*key_);                  // relit l'index et propose la reprise
        if (!resume) {
            resumeUntil_ = TimePoint{};
        }
    }
    if (hooks_.powerChanged) {
        hooks_.powerChanged(true);
    }
    buildView();
}

void UsbController::powerOff() {
    if (!power_) {
        return;
    }
    // Lecture arrêtée, reprise enregistrée, scan suspendu, sortie libérée (§9.3)
    endAlbumEqualizer();   // les autres appareils retrouvent les réglages de l'utilisateur
    saveResume();
    engine_.abortIo();
    engine_.stop();
    scanner_->stop();
    scanning_ = false;
    closeNavigation();
    sourceList_ = false;
    bluetooth_.close();
    pressed_.clear();
    errorUntil_ = TimePoint{};
    resumeUntil_ = TimePoint{};
    power_ = false;
    engine_.release(3000);
    if (hooks_.powerChanged) {
        hooks_.powerChanged(false);
    }
    buildView();
}

void UsbController::flush() {
    saveResume();
}

void UsbController::prepareRemoval(const UsbKey& removed) {
    if (!key_ || key_->id != removed.id) {
        return;
    }
    // Ni attente de lecture réseau, ni fichier ouvert : le système peut éjecter
    engine_.abortIo();
    engine_.stop();
    scanner_->cancel();
    engine_.sync(1500);
    scanner_->stop();
}

// ---------------------------------------------------------------- entrées

void UsbController::tick(TimePoint now) {
    now_ = now;
    bluetooth_.tick(now);
    followSystemVolume();
    keepAlbumEqualizerEdit();
    std::deque<UsbInput> inputs;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        inputs.swap(inputs_);
    }
    for (const UsbInput& input : inputs) {
        handle(input);
    }
    if (services_.sources) {
        for (const SourceEvent& event : services_.sources->takeEvents()) {
            handleSourceEvent(event);
        }
    }
    for (const EngineEvent& event : engine_.takeEvents()) {
        handleEngineEvent(event);
    }
    finishPicker();
    finishContact();
    if (scanning_ && scanner_ && !scanner_->running()) {
        scanning_ = false;
    }

    if (!sourceList_ || !power_) {
        keyMenu_ = KeyMenu{};
        rename_ = Rename{};
    }
    if (!power_) {
        contactInput_ = ContactInput{};
    }
    // Appui long sur Lecture devant un répertoire : le carrousel, sur le premier album de ce répertoire
    if (power_ && !pressed_.empty() && !longHandled_ && pressed_ == "play" && nav_.active &&
        nav_.mode == NavMode::Folders && !sourceList_ && !helpOpen_ && !rename_.active &&
        !keyMenu_.open && !bluetooth_.visible() && now_ - pressedAt_ >= cdpack::delays().usb.longPress) {
        longHandled_ = true;
        longMenu_ = true;
        std::string folder = nav_.folder;
        if (nav_.selected >= 0 && nav_.selected < static_cast<int>(nav_.entries.size()) &&
            nav_.entries[static_cast<size_t>(nav_.selected)].kind == NavEntry::Kind::Folder) {
            folder = nav_.entries[static_cast<size_t>(nav_.selected)].value;
        }
        carouselAtFolder(folder);
    }
    // Appui long sur Préc. et Suiv. : avance ou retour rapide (EF-PLY-04)
    if (power_ && !pressed_.empty() && !longHandled_ &&
        (pressed_ == "next" || pressed_ == "previous") && now_ - pressedAt_ >= cdpack::delays().usb.longPress &&
        !nav_.active && !sourceList_ && !engineItems_.empty()) {
        longHandled_ = true;
        scrubbing_ = true;
        engine_.scrub(pressed_ == "next" ? 1 : -1);
    }
    if (power_) {
        if (resumeUntil_ != TimePoint{} && now_ >= resumeUntil_) {
            resumeUntil_ = TimePoint{};         // sans réponse : ignorée (P13)
            savedResume_.reset();
        }
        if ((nav_.active || sourceList_) && now_ - interactionAt_ >= cdpack::delays().usb.idleReturn) {
            closeNavigation();
            sourceList_ = false;
        }
        if (!nav_.typed.empty() && now_ - nav_.typedAt >= cdpack::delays().usb.typedKeep) {
            nav_.typed.clear();
        }
        if (errorUntil_ != TimePoint{} && now_ >= errorUntil_) {
            errorUntil_ = TimePoint{};
        }
        if (indexDirty_ && (now_ - lastRefresh_ >= cdpack::delays().usb.indexRefresh || !snapshot_)) {
            refreshSnapshot(false);
        }
        // Clé ou dossier choisi : la liste des artistes (puis des albums) est proposée dès que
        // l'index contient des pistes, sauf reprise, popup ou lecture en cours
        if (offerNavigation_ && key_ && !scanning_ && snapshot_ && snapshot_->trackCount() > 0 &&
            engineItems_.empty() && !nav_.active && !sourceList_ && !helpOpen_ && !rename_.active &&
            !keyMenu_.open && resumeUntil_ == TimePoint{}) {
            offerNavigation_ = false;
            if (!openCarousel()) {      // les pochettes de la clé ; à défaut, la liste des artistes
                openNavigation();
            }
        }
        if (nav_.active && indexDirty_.load() == false && nav_.entries.empty()) {
            navRebuild();
        }
        if (engineItems_.size() > 0 && now_ - lastSave_ >= cdpack::delays().usb.resumeSave) {
            saveResume();
        }
    }
    buildView();
}

void UsbController::handle(const UsbInput& input) {
    switch (input.type) {
    case UsbInput::Type::PointerDown:
        pointerDown(input.text);
        break;
    case UsbInput::Type::PointerUp:
        pointerUp(input.text, input.index);
        break;
    case UsbInput::Type::PointerCancel:
        if (scrubbing_) {
            engine_.scrub(0);
            scrubbing_ = false;
        }
        pressed_.clear();
        break;
    case UsbInput::Type::Volume:
        if (power_) {
            setVolume(input.index);
        }
        break;
    case UsbInput::Type::Wheel:
        if (!power_) {
            break;
        }
        interactionAt_ = now_;
        if (input.text == "carousel") {
            if (carousel_.open) {
                carouselMove(input.index);   // molette et glissement du doigt : une position par cran
            }
        } else if (input.text == "queue") {
            queueScroll_ = std::max(0, queueScroll_ + input.index);   // bornée à la reconstruction de la vue
        } else if (input.text == "lcd" && bluetooth_.visible()) {
            bluetooth_.move(input.index > 0 ? 1 : -1);
        } else if (input.text == "lcd" && (nav_.active || sourceList_)) {
            if (sourceList_) {
                sourceSelected_ = std::clamp(sourceSelected_ + (input.index > 0 ? 1 : -1), 0,
                                             static_cast<int>(sourceEntries_.size()) - 1);
            } else {
                navMove(input.index > 0 ? 1 : -1);
            }
        } else {
            setVolume(volume_ - input.index);       // vers le haut : le volume monte
        }
        break;
    case UsbInput::Type::Key:
        key(input);
        break;
    case UsbInput::Type::ChooseSource:
    case UsbInput::Type::ManageKeys:
        if (power_ && !helpOpen_ && !rename_.active && !keyMenu_.open) {
            input.type == UsbInput::Type::ManageKeys ? manageKeys() : openSourceList();
        }
        break;
    }
}

void UsbController::pointerDown(const std::string& target) {
    if (!power_ && target != "power") {
        return;
    }
    pressed_ = target;
    pressedAt_ = now_;
    longHandled_ = false;
}

void UsbController::pointerUp(const std::string& target, int row) {
    const bool wasLong = longHandled_ && (scrubbing_ || longMenu_);
    longMenu_ = false;
    if (scrubbing_) {
        engine_.scrub(0);
        scrubbing_ = false;
    }
    pressed_.clear();
    longHandled_ = false;
    if (wasLong) {
        return;                      // le geste long a déjà agi
    }
    activate(target, row);
}

// Clic court sur l'afficheur : la ligne touchée de la liste des sources ou de la navigation
void UsbController::lcdClick(int row) {
    if (helpOpen_ || rename_.active || keyMenu_.open || contactInput_.active) {
        return;
    }
    if (!key_ && !sourceList_ && !bluetooth_.visible()) {
        openSourceList();                         // « INSERER UNE CLE » : un toucher, où qu'il tombe, ouvre le choix de la clé
        return;
    }
    if (row < 0) {
        return;
    }
    if (bluetooth_.visible()) {
        if (row == 0) {
            bluetooth_.choose(bluetooth_.view().selected, now_);
        } else {
            bluetooth_.move(row);
        }
        return;
    }
    if (sourceList_) {
        if (row == 0) {
            chooseSource();               // la ligne sélectionnée : validée, comme Lecture
        } else {
            sourceSelected_ = std::clamp(sourceSelected_ + row, 0, static_cast<int>(sourceEntries_.size()) - 1);
        }
    } else if (nav_.active) {
        if (row == 0) {
            navEnter();
        } else {
            navMove(row);
        }
    }
}

void UsbController::activate(const std::string& target, int row) {
    if (target == "lcd") {
        if (power_) {
            interactionAt_ = now_;
            lcdClick(row);
        }
        return;
    }
    if (target == "power") {
        power_ ? powerOff() : powerOn(true);
        return;
    }
    if (!power_) {
        // Les boutons de choix d'appareil restent cliquables appareil éteint : l'hôte affiche
        // l'appareil choisi et le met sous tension, sans lecture (cahier §E1)
        if (target.rfind("switch:", 0) == 0 && hooks_.switchTo) {
            hooks_.switchTo(target.substr(7));
        }
        return;
    }
    interactionAt_ = now_;
    command(target);
}

void UsbController::command(const std::string& name) {
    // Liste des sorties Bluetooth : Lecture valide, Précédent et Suivant parcourent, Stop annule
    if (bluetooth_.visible()) {
        if (name == "play") {
            bluetooth_.choose(bluetooth_.view().selected, now_);
        } else if (name == "next" || name == "previous") {
            bluetooth_.move(name == "next" ? 1 : -1);
        } else if (name == "stop" || name == "bluetooth") {
            bluetooth_.cancel();
        }
        return;
    }
    if (name == "bluetooth" && !helpOpen_ && !rename_.active && !keyMenu_.open && !contactInput_.active) {
        closeNavigation();
        sourceList_ = false;
        if (!bluetooth_.open(now_)) {
            // Pas de Bluetooth dans cette installation : la touche reste sans effet
        }
        return;
    }
    if (contactInput_.active) {
        if (name == "play") {
            finishContactInput(true);
        } else if (name == "stop") {
            finishContactInput(false);
        }
        return;
    }
    // Popup du décodeur AAC : Lecture ou Stop la ferme
    if (helpOpen_) {
        if (name == "play" || name == "stop") {
            helpOpen_ = false;
            contactPopup_ = false;
        }
        return;
    }
    if (rename_.active) {
        if (name == "play") {
            finishRename(true);
        } else if (name == "stop") {
            finishRename(false);
        }
        return;
    }
    if (keyMenu_.open) {
        if (name == "play") {
            chooseMenuEntry();
        } else if (name == "stop" || name == "source") {
            keyMenu_ = KeyMenu{};
        } else if (name == "next" || name == "previous") {
            keyMenu_.selected = std::clamp(keyMenu_.selected + (name == "next" ? 1 : -1), 0,
                                           static_cast<int>(keyMenu_.entries.size()) - 1);
        }
        return;
    }
    if (carouselCommand(name)) {
        return;
    }
    if (name == "play") {
        if (sourceList_) {
            chooseSource();
        } else if (nav_.active) {
            navEnter();
        } else if (resumeUntil_ != TimePoint{} && savedResume_) {
            acceptResume();
        } else {
            playPause();
        }
    } else if (name == "stop") {
        stopPlayback();
    } else if (name == "next" || name == "previous") {
        const int delta = name == "next" ? 1 : -1;
        if (sourceList_) {
            sourceSelected_ = std::clamp(sourceSelected_ + delta, 0,
                                         static_cast<int>(sourceEntries_.size()) - 1);
        } else if (nav_.active) {
            navMove(delta);
        } else if (!engineItems_.empty()) {
            delta > 0 ? engine_.next() : engine_.previous();
        }
    } else if (name == "source") {
        sourceList_ ? (void)(sourceList_ = false) : openSourceList();
    } else if (name == "shuffle") {
        cycleShuffle();
    } else if (name == "repeat") {
        cycleRepeat();
    } else if (name == "navigate") {
        folderButton();
    } else if (name == "navigate:artists") {
        // Liste des artistes : plus de touche pour elle, gardée pour les essais et les télécommandes
        key_ ? openNavigation() : openSourceList();
    } else if (name == "mute") {
        toggleMute();
    } else if (name == "switch:radio" || name == "switch:cd" || name == "switch:usb") {
        if (hooks_.switchTo) {
            hooks_.switchTo(name.substr(7));
        }
    } else if (name == "eq") {
        // La fenêtre de l'égaliseur appartient à l'hôte, comme la bascule d'appareil
        if (hooks_.switchTo) {
            hooks_.switchTo("eq");
        }
    }
}

void UsbController::key(const UsbInput& input) {
    std::string name = input.text;
    if (name.size() == 1) {
        name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    }
    if (input.ctrl) {
        const std::string action = cdpack::keyCommand("usb", "ctrl", name);
        if (action == "quitter") {
            quit_ = true;
            if (hooks_.quit) {
                hooks_.quit();
            }
        } else if (action == "changer_source" && power_ && hooks_.switchTo) {
            hooks_.switchTo("cd");            // CD -> tuner -> USB -> CD
        }
        return;
    }
    if (!power_) {
        return;
    }
    interactionAt_ = now_;
    if (helpOpen_) {
        if (cdpack::keyCommand("usb", "aide", name) == "fermer") {
            helpOpen_ = false;
            contactPopup_ = false;
        }
        return;
    }
    if (contactInput_.active) {
        contactInputKey(input.text);
        return;
    }
    if (rename_.active) {
        renameInput(input.text);        // la casse compte pour un nom
        return;
    }
    if (keyMenu_.open) {
        const std::string action = cdpack::keyCommand("usb", "menu_cle", name);
        if (action == "fermer") {
            keyMenu_ = KeyMenu{};
        } else if (action == "choisir") {
            chooseMenuEntry();
        } else if (action == "precedent") {
            command("previous");
        } else if (action == "suivant") {
            command("next");
        }
        return;
    }
    if (bluetooth_.visible()) {
        const std::string action = cdpack::keyCommand("usb", "bluetooth", name);
        if (action == "annuler") {
            bluetooth_.cancel();
        } else if (action == "lecture") {
            command("play");
        } else if (action == "precedent") {
            command("previous");
        } else if (action == "suivant") {
            command("next");
        }
        return;
    }
    if (sourceList_) {
        const std::string action = cdpack::keyCommand("usb", "sources", name);
        if (action == "fermer") {
            sourceList_ = false;
        } else if (action == "choisir") {
            chooseSource();
        } else if (action == "precedent") {
            command("previous");
        } else if (action == "suivant") {
            command("next");
        }
        return;
    }
    if (nav_.active) {
        // Les lettres et l'espace servent à la saisie : pas de raccourcis (EF-PLY-02)
        const std::string action = cdpack::keyCommand("usb", "navigation", name);
        if (action == "fermer") {
            closeNavigation();
        } else if (action == "monter") {
            navUp();
        } else if (action == "entrer") {
            navEnter();
        } else if (action == "precedent") {
            navMove(-1);
        } else if (action == "suivant") {
            navMove(1);
        } else if (action == "espace") {
            navType(' ');
        } else if (action == "saisie") {
            navType(name[0]);
        }
        return;
    }
    if (carousel_.open && errorUntil_ == TimePoint{}) {
        const std::string action = cdpack::keyCommand("usb", "carrousel", name);
        if (action == "fermer") {
            closeCarousel();
        } else if (action == "entrer") {
            carouselEnter();
        } else if (action == "precedent") {
            carouselMove(-1);
        } else if (action == "suivant") {
            carouselMove(1);
        } else if (action == "saisie") {
            carouselType(name[0]);
        } else {
            // Le volume, la sourdine et le choix de la source restent accessibles
            const std::string main = cdpack::keyCommand("usb", "principal", name);
            if (main == "source") {
                command("source");
            } else if (main == "muet") {
                toggleMute();
            } else if (main == "volume_plus" || main == "volume_moins") {
                setVolume(volume_ + (main == "volume_plus" ? 1 : -1) * cdpack::delays().usb.volumeStep);
            }
        }
        return;
    }
    if (errorUntil_ != TimePoint{} && cdpack::keyCommand("usb", "erreur", name) == "acquitter") {
        errorUntil_ = TimePoint{};
        return;
    }
    const std::string action = cdpack::keyCommand("usb", "principal", name);
    if (action == "lecture") {
        command("play");
    } else if (action == "arret") {
        command("stop");
    } else if (action == "precedent") {
        command("previous");
    } else if (action == "suivant") {
        command("next");
    } else if (action == "volume_plus") {
        setVolume(volume_ + cdpack::delays().usb.volumeStep);
    } else if (action == "volume_moins") {
        setVolume(volume_ - cdpack::delays().usb.volumeStep);
    } else if (action == "muet") {
        toggleMute();
    } else if (action == "source") {
        command("source");
    } else if (action == "parcourir") {
        command("navigate");
    } else if (action == "aleatoire") {
        cycleShuffle();
    } else if (action == "repetition") {
        cycleRepeat();
    } else if (action == "gain") {
        cycleReplayGain();
    } else if (action == "reprise_annuler") {
        resumeUntil_ = TimePoint{};
    }
}

// ---------------------------------------------------------------- volume

void UsbController::setVolume(int volume, bool show) {
    volume_ = cdp::limitVolume(volume);
    muted_ = false;
    systemVolume_.set(volume_);
    engine_.setVolume(systemVolume_.gain(volume_));
    engine_.setMuted(false);
    if (show) {
        volumeUntil_ = now_ + cdpack::delays().usb.volumeShown;
    }
}

void UsbController::toggleMute() {
    muted_ = !muted_;
    engine_.setMuted(muted_);
    volumeUntil_ = now_ + cdpack::delays().usb.volumeShown;
}

void UsbController::followSystemVolume() {
    int level = volume_;
    if (!systemVolume_.follow(level)) {
        return;
    }
    engine_.setVolume(systemVolume_.gain(level));
    if (level == volume_) {
        return;
    }
    volume_ = level;
    if (muted_ && level > 0) {
        muted_ = false;
        engine_.setMuted(false);
    }
    if (power_) {
        volumeUntil_ = now_ + cdpack::delays().usb.volumeShown;
    }
}

// ---------------------------------------------------------------- égaliseur de l'album

namespace {

// Courbe retouchée, dans la table des valeurs diverses : gains séparés par des espaces
bool parseGains(const std::string& text, cdp::EqGains& gains) {
    std::istringstream in(text);
    for (float& gain : gains) {
        int tenths = 0;
        if (!(in >> tenths)) {
            return false;
        }
        gain = static_cast<float>(tenths) / 10.0f;
    }
    return true;
}

std::string formatGains(const cdp::EqGains& gains) {
    std::string out;
    for (const float gain : gains) {
        out += std::to_string(std::lround(gain * 10.0f)) + ' ';
    }
    return out;
}

} // namespace

void UsbController::applyAlbumEqualizer(size_t index) {
    if (!services_.autoEqualizer || !key_ || index >= engineItems_.size()) {
        return;
    }
    const ResolvedTrack* track = trackAt(engineItems_[index].path);
    if (!track) {
        return;
    }
    const std::string album = "eq|" + key_->id + "|" + track->albumDir;
    if (album == eqAlbum_) {
        return;
    }
    keepAlbumEqualizerEdit();
    // La retouche de l'utilisateur pour cet album passe avant le style du genre
    cdp::EqGains gains{};
    if (services_.store && parseGains(services_.store->meta(album), gains)) {
        cdp::beginAlbumCurve(gains, -1);
        eqAlbum_ = album;
        return;
    }
    // Genre de l'album : le style le plus fréquent parmi ses pistes
    std::array<int, cdp::kEqStyleCount> votes{};
    for (const auto& entry : byPath_) {
        if (entry.second->albumDir == track->albumDir) {
            const int style = eqStyleForGenre(entry.second->genre.value);
            if (style >= 0) {
                ++votes[static_cast<size_t>(style)];
            }
        }
    }
    const auto best = std::max_element(votes.begin(), votes.end());
    if (*best == 0) {
        endAlbumEqualizer();   // genre absent ou inconnu : les réglages de l'utilisateur
        return;
    }
    const int style = static_cast<int>(best - votes.begin());
    cdp::beginAlbumCurve(cdp::eqStyleGains(style), style);
    eqAlbum_ = album;
}

void UsbController::keepAlbumEqualizerEdit() {
    cdp::EqGains gains{};
    if (!eqAlbum_.empty() && cdp::takeAlbumCurveEdit(gains) && services_.store) {
        services_.store->setMeta(eqAlbum_, formatGains(gains));
    }
}

void UsbController::endAlbumEqualizer() {
    if (eqAlbum_.empty()) {
        return;
    }
    keepAlbumEqualizerEdit();
    cdp::endAlbumCurve();
    eqAlbum_.clear();
}

// ---------------------------------------------------------------- sources

void UsbController::handleSourceEvent(const SourceEvent& event) {
    switch (event.type) {
    case SourceEvent::Type::KeyArrived:
        // Une clé branchée sans clé insérée est prise en compte, sans bascule (EF-SRC-13) ;
        // si une clé est déjà là, la nouvelle n'est qu'ajoutée à la liste (P5)
        if (!key_) {
            insertKey(event.key);
        }
        break;
    case SourceEvent::Type::KeyRemoved:
        if (key_ && key_->id == event.key.id) {
            ejectKey();
        }
        break;
    case SourceEvent::Type::KeyOnline:
        if (key_ && key_->id == event.key.id) {
            key_->online = true;
            key_->kind = event.key.kind;
            if (power_ && !scanning_) {
                startScan();
            }
        } else if (!key_ && services_.store &&
                   event.key.id == services_.store->lastKey() && event.key.isVirtual()) {
            insertKey(event.key);        // la dernière clé utilisée, en ligne au démarrage
        }
        break;
    case SourceEvent::Type::KeyOffline:
        if (key_ && key_->id == event.key.id) {
            key_->online = false;
        }
        break;
    case SourceEvent::Type::KeyNotMounted:
        if (power_) {
            showError(message("erreur.cle_non_montee"), event.key.label);
        }
        break;
    case SourceEvent::Type::RemovalRequested:
        break;                           // traitée de façon synchrone par prepareRemoval
    case SourceEvent::Type::KeysChanged:
        if (sourceList_) {
            // La liste est relue, la sélection reste sur la même clé
            std::string selected;
            if (sourceSelected_ >= 0 && static_cast<size_t>(sourceSelected_) < sourceKeys_.size()) {
                selected = sourceKeys_[static_cast<size_t>(sourceSelected_)].id;
            }
            openSourceList();
            for (size_t i = 0; i < sourceKeys_.size(); ++i) {
                if (!selected.empty() && sourceKeys_[i].id == selected) {
                    sourceSelected_ = static_cast<int>(i);
                }
            }
        }
        break;
    }
}

void UsbController::insertKey(const UsbKey& key) {
    if (scanner_) {
        scanner_->stop();
    }
    scanning_ = false;
    engineItems_.clear();
    scopeItems_.clear();
    playing_ = false;
    cued_ = false;
    offerNavigation_ = true;      // la liste des artistes et albums s'affiche une fois l'index prêt
    key_ = key;
    enrichedAlbums_.clear();      // les albums de l'autre clé restent dans la file en cours
    closeCarousel();
    albumArt_.clear();
    index_.clear();
    snapshot_.reset();
    byPath_.clear();
    totalSeconds_ = 0;
    scopeKind_ = ScopeKind::Key;
    scopeValue_.clear();
    savedResume_.reset();
    resumeUntil_ = TimePoint{};
    firstDir_.clear();
    closeNavigation();
    sourceList_ = false;
    if (!services_.store) {
        return;
    }
    // Index en cache : la première piste est jouable tout de suite (ENF-02)
    index_.apply(services_.store->loadKey(key.id));
    indexDirty_ = true;
    refreshSnapshot(true);
    savedResume_ = services_.store->loadResume(key.id);
    if (savedResume_) {
        if (!systemVolume_.linked() && cdp::startVolume() < 0) {
            volume_ = std::clamp(savedResume_->volume, 0, cdp::volumeLimit());
            engine_.setVolume(volume_);
        }
        shuffle_ = std::clamp(savedResume_->shuffle, 0, 2);
        repeat_ = std::clamp(savedResume_->repeat, 0, 2);
        engine_.setRepeat(repeat_);
        engine_.setShuffledTracks(shuffle_ == 1);
        // Une piste devenue introuvable reste proposée : la lecture reprendra alors au début de la
        // portée (EF-PLY-12)
        if (!savedResume_->trackPath.empty()) {
            if (trackAt(savedResume_->trackPath)) {
                firstDir_ = parentDir(savedResume_->trackPath);
            }
            if (power_) {
                resumeUntil_ = now_ + cdpack::delays().usb.resumePrompt;
            }
        } else {
            savedResume_.reset();
        }
    }
    services_.store->setLastKey(key.id);
    engine_.setIoPolicy(key.kind == UsbKey::Kind::Network ? IoPolicy::network() : IoPolicy::local());
    if (power_ && key.online) {
        startScan();
    }
}

void UsbController::ejectKey() {
    endAlbumEqualizer();
    saveResume();
    engine_.abortIo();
    engine_.stop();
    if (scanner_) {
        scanner_->stop();
    }
    scanning_ = false;
    closeNavigation();
    sourceList_ = false;
    key_.reset();
    index_.clear();
    snapshot_.reset();
    byPath_.clear();
    engineItems_.clear();
    scopeItems_.clear();
    playing_ = false;
    savedResume_.reset();
    resumeUntil_ = TimePoint{};
}

void UsbController::startScan() {
    if (!key_ || !scanner_) {
        return;
    }
    ScanOptions options;
    options.keyId = key_->id;
    options.keyLabel = key_->label;
    options.root = key_->root;
    options.firstDir = firstDir_;
    ScanCallbacks callbacks;
    callbacks.onTracks = [this](const std::vector<IndexedTrack>& tracks) {
        index_.apply(tracks);
        indexDirty_ = true;
        if (hooks_.wake) {
            hooks_.wake();
        }
    };
    callbacks.onRemoved = [this](const std::vector<std::string>& paths) {
        index_.remove(paths);
        indexDirty_ = true;
    };
    callbacks.onProgress = [this](size_t files) {
        scanFiles_ = files;
        if (hooks_.wake) {
            hooks_.wake();
        }
    };
    callbacks.onFinished = [this](const ScanStats&) {
        scanning_ = false;
        indexDirty_ = true;
        if (hooks_.wake) {
            hooks_.wake();
        }
    };
    scanning_ = true;
    scanFiles_ = 0;
    scanner_->start(std::move(options), std::move(callbacks));
}

void UsbController::refreshSnapshot(bool force) {
    if (!force && !indexDirty_) {
        return;
    }
    indexDirty_ = false;
    lastRefresh_ = now_;
    snapshot_ = index_.snapshot();
    byPath_.clear();
    totalSeconds_ = 0;
    for (const ResolvedTrack& track : snapshot_->tracks) {
        byPath_[track.relPath] = &track;
        totalSeconds_ += track.duration;
    }
    if (nav_.active) {
        navRebuild();
    }
    if (carousel_.open) {
        carouselRebuild();
    }
    enrichSnapshot();
}

void UsbController::openSourceList() {
    if (!services_.sources) {
        return;
    }
    closeNavigation();
    closeCarousel();
    sourceKeys_ = services_.sources->keys();
    sourceEntries_.clear();
    sourceSelected_ = 0;
    for (size_t i = 0; i < sourceKeys_.size(); ++i) {
        const UsbKey& k = sourceKeys_[i];
        sourceEntries_.push_back({k.label, k.kind, k.online, false});
        if (key_ && k.id == key_->id) {
            sourceSelected_ = static_cast<int>(i);
        }
    }
    sourceEntries_.push_back({message("afficheur.source.ajouter"), UsbKey::Kind::LocalFolder, true, true});
    sourceList_ = true;
    managingKeys_ = false;
    interactionAt_ = now_;
}

bool UsbController::selectedIsVirtualKey() const {
    if (sourceSelected_ < 0 || sourceSelected_ >= static_cast<int>(sourceEntries_.size()) ||
        sourceEntries_[static_cast<size_t>(sourceSelected_)].add ||
        static_cast<size_t>(sourceSelected_) >= sourceKeys_.size()) {
        return false;
    }
    return sourceKeys_[static_cast<size_t>(sourceSelected_)].kind != UsbKey::Kind::Physical;
}

void UsbController::openKeyMenu() {
    const UsbKey& chosen = sourceKeys_[static_cast<size_t>(sourceSelected_)];
    keyMenu_ = KeyMenu{};
    keyMenu_.open = true;
    keyMenu_.keyId = chosen.id;
    keyMenu_.label = chosen.label;
    // Sans clavier physique, il n'y a pas de saisie : l'entrée est absente
    if (services_.keyboard) {
        keyMenu_.entries.push_back(message("afficheur.menu_cle.renommer"));
    }
    keyMenu_.entries.push_back(message("afficheur.menu_cle.retirer"));
    interactionAt_ = now_;
}

void UsbController::chooseMenuEntry() {
    if (keyMenu_.selected < 0 || keyMenu_.selected >= static_cast<int>(keyMenu_.entries.size())) {
        keyMenu_ = KeyMenu{};
        return;
    }
    const std::string entry = keyMenu_.entries[static_cast<size_t>(keyMenu_.selected)];
    const std::string id = keyMenu_.keyId;
    if (entry == message("afficheur.menu_cle.renommer")) {
        rename_.active = true;
        rename_.keyId = id;
        rename_.text = keyMenu_.label;
        keyMenu_ = KeyMenu{};
        return;
    }
    // RETIRER : la clé insérée est d'abord éjectée ; ses fichiers restent intacts (EF-SRC-15)
    keyMenu_ = KeyMenu{};
    if (key_ && key_->id == id) {
        ejectKey();
    }
    if (services_.sources) {
        services_.sources->removeKey(id);
    }
    openSourceList();
}

namespace {

// Nombre de caractères UTF-8
size_t charCount(const std::string& text) {
    size_t n = 0;
    for (const char c : text) {
        n += (static_cast<unsigned char>(c) & 0xC0) != 0x80 ? 1 : 0;
    }
    return n;
}

} // namespace

void UsbController::renameInput(const std::string& name) {
    if (name == "Escape") {
        finishRename(false);
    } else if (name == "Enter") {
        finishRename(true);
    } else if (name == "Backspace") {
        // Efface le dernier caractère UTF-8
        while (!rename_.text.empty() &&
               (static_cast<unsigned char>(rename_.text.back()) & 0xC0) == 0x80) {
            rename_.text.pop_back();
        }
        if (!rename_.text.empty()) {
            rename_.text.pop_back();
        }
    } else if (!name.empty() && charCount(name) == 1 && static_cast<unsigned char>(name[0]) >= 0x20 &&
               static_cast<unsigned char>(name[0]) != 0x7F &&
               charCount(rename_.text) < kMaxNameChars) {
        rename_.text += name;                     // un caractère imprimable
    }
}

void UsbController::finishRename(bool accept) {
    const Rename done = rename_;
    rename_ = Rename{};
    if (accept && services_.sources) {
        size_t first = done.text.find_first_not_of(' ');
        const size_t last = done.text.find_last_not_of(' ');
        const std::string name = first == std::string::npos ? std::string() : done.text.substr(first, last - first + 1);
        if (!name.empty() && services_.sources->renameKey(done.keyId, name) && key_ && key_->id == done.keyId) {
            key_->label = name;
        }
    }
    openSourceList();
    for (size_t i = 0; i < sourceKeys_.size(); ++i) {
        if (sourceKeys_[i].id == done.keyId) {
            sourceSelected_ = static_cast<int>(i);
        }
    }
}

void UsbController::showDecoderHelp() {
    if (helpShown_) {
        return;                                   // une seule fois par mise en marche
    }
    helpShown_ = true;
    helpLines_ = cdpaac::decoderHelp(cdpaac::detectSystem(), services_.decoderMessages);
    helpOpen_ = true;
}

// Liste des clés pour renommer ou retirer : un dossier ajouté ouvre son menu au lieu d'être inséré
void UsbController::manageKeys() {
    openSourceList();
    managingKeys_ = true;
    const int shown = sourceSelected_;
    for (sourceSelected_ = 0; sourceSelected_ < static_cast<int>(sourceKeys_.size()); ++sourceSelected_) {
        if (selectedIsVirtualKey()) {
            return;
        }
    }
    sourceSelected_ = shown;
}

void UsbController::chooseSource() {
    if (sourceSelected_ < 0 || sourceSelected_ >= static_cast<int>(sourceEntries_.size())) {
        sourceList_ = false;
        return;
    }
    if (managingKeys_ && selectedIsVirtualKey()) {
        openKeyMenu();
        return;
    }
    if (sourceEntries_[static_cast<size_t>(sourceSelected_)].add) {
        addFolderFromPicker();
        return;
    }
    const UsbKey chosen = sourceKeys_[static_cast<size_t>(sourceSelected_)];
    if (!chosen.online) {
        if (services_.sources) {
            services_.sources->requestCheck();   // relance le test, sans changer de source
        }
        return;
    }
    sourceList_ = false;
    if (key_ && key_->id == chosen.id) {
        return;                                   // la clé déjà insérée : la liste se ferme
    }
    if (key_) {
        ejectKey();
    }
    insertKey(chosen);
}

void UsbController::addFolderFromPicker() {
    if (!services_.picker || !services_.picker->available() || !services_.sources) {
        sourceList_ = false;
        showError(message("erreur.aucun_selecteur"), "");
        return;
    }
    if (pending_ && pending_->running) {
        return;
    }
    if (pickerThread_.joinable()) {
        pickerThread_.join();
    }
    pending_ = std::make_shared<Pending>();
    pending_->running = true;
    auto pending = pending_;
    IFolderPicker* picker = services_.picker;
    SourceManager* sources = services_.sources;
    std::function<void()> wake = hooks_.wake;
    const std::string title = message("selecteur.titre");
    pickerThread_ = std::thread([pending, picker, sources, wake, title] {
        const auto folder = picker->pick(title);
        if (folder) {
            pending->folder = folder;
            pending->result = sources->addFolder(*folder, "", &pending->key);
        }
        pending->done = true;
        if (wake) {
            wake();
        }
    });
}

void UsbController::finishPicker() {
    if (!pending_ || !pending_->done) {
        return;
    }
    if (pickerThread_.joinable()) {
        pickerThread_.join();
    }
    const std::shared_ptr<Pending> done = std::move(pending_);
    pending_.reset();
    done->running = false;
    if (!done->folder) {
        return;                                   // annulé
    }
    switch (done->result) {
    case SourceManager::AddResult::Added:
        sourceList_ = false;
        if (key_) {
            ejectKey();
        }
        insertKey(done->key);
        break;
    case SourceManager::AddResult::TooMany:
        showError(message("erreur.cles_maximum"), "");
        break;
    case SourceManager::AddResult::NotFound:
        showError(message("erreur.dossier_introuvable"), cdp::pathToUtf8(*done->folder));
        break;
    case SourceManager::AddResult::Duplicate:
        if (services_.sources) {
            if (const auto existing = services_.sources->find(keyIdForFolder(*done->folder))) {
                sourceList_ = false;
                if (!key_ || key_->id != existing->id) {
                    if (key_) {
                        ejectKey();
                    }
                    insertKey(*existing);
                }
            }
        }
        break;
    }
}

// ---------------------------------------------------------------- lecture

void UsbController::showError(const std::string& title, const std::string& detail) {
    errorTitle_ = title;
    errorDetail_ = detail;
    errorUntil_ = now_ + cdpack::delays().usb.errorShown;
}

void UsbController::playPause() {
    if (!key_) {
        openSourceList();                         // sans clé, Lecture ouvre le choix de la clé
        return;
    }
    const EngineStatus status = engine_.status();
    if (status.state == EngineState::Playing) {
        engine_.pause();
        return;
    }
    if (!engineItems_.empty() && status.state != EngineState::Playing) {
        engine_.resume();                         // pause, arrêt ou reprise après coupure
        return;
    }
    refreshSnapshot(false);
    if (!snapshot_ || snapshot_->trackCount() == 0) {
        if (!scanning_) {
            showError(message("erreur.aucun_fichier"), "");
        }
        return;
    }
    startPlayback(scopeKind_, scopeValue_, "", 0);
}

void UsbController::stopPlayback() {
    if (sourceList_) {
        sourceList_ = false;
        return;
    }
    if (nav_.active) {
        navUp();
        return;
    }
    if (resumeUntil_ != TimePoint{}) {
        resumeUntil_ = TimePoint{};               // « STOP : NON »
        savedResume_.reset();
        return;
    }
    if (engineItems_.empty()) {
        return;
    }
    const EngineStatus status = engine_.status();
    if (status.state == EngineState::Playing || status.state == EngineState::Paused) {
        saveResume();
        engine_.stop();
        return;
    }
    openCurrentFolder();                          // musique arrêtée ou non démarrée : son répertoire
}

void UsbController::startPlayback(ScopeKind kind, const std::string& value,
                                  const std::string& startPath, double seconds,
                                  const ResumeState* restore) {
    refreshSnapshot(false);
    if (!snapshot_ || !key_) {
        return;
    }
    std::vector<QueueItem> items = snapshot_->scope(kind, value);
    if (items.empty()) {
        showError(message("erreur.aucun_fichier"), "");
        return;
    }
    scopeKind_ = kind;
    scopeValue_ = value;
    scopeItems_ = items;
    const size_t start = startPath.empty() ? 0 : LibrarySnapshot::indexOf(items, startPath);
    // Reprise d'une piste qui n'existe plus : au début de la portée (EF-PLY-12)
    if (restore && !startPath.empty() && items[start].path != startPath) {
        seconds = 0;
        restore = nullptr;
    }
    queue_ = PlayQueue(restore && restore->seed ? restore->seed : static_cast<uint64_t>(now_.time_since_epoch().count()));
    queue_.setModes(static_cast<ShuffleMode>(shuffle_), RepeatMode::Off);
    queue_.setScope(items, start);
    if (restore && shuffle_ != 0 && !restore->order.empty()) {
        queue_.restore(restore->seed, restore->order, restore->orderPos);
    }
    // File du moteur : l'ordre de lecture complet, la piste choisie en premier
    // aléatoire, ou dans l'ordre à partir d'elle
    std::vector<fs::path> paths;
    engineItems_.clear();
    size_t engineStart = 0;
    if (shuffle_ == 0) {
        engineItems_ = items;
        engineStart = start;
    } else {
        const std::vector<uint32_t> order = queue_.order();
        for (const uint32_t i : order) {
            engineItems_.push_back(items[i]);
        }
        engineStart = queue_.position();
    }
    for (const QueueItem& item : engineItems_) {
        paths.push_back(absolute(item.path));
    }
    queueOffset_ = 0;
    orderDirty_ = true;
    cued_ = false;
    playing_ = true;
    currentIndex_ = engineStart;
    engine_.setRepeat(repeat_);
    engine_.setShuffledTracks(shuffle_ == 1);
    engine_.play(std::move(paths), engineStart, seconds, restore != nullptr);   // reprise : fondu d'entrée (EF-PLY-13)
    lastSave_ = now_;
    closeNavigation();
    sourceList_ = false;
}

void UsbController::cuePlayback(ScopeKind kind, const std::string& value) {
    startPlayback(kind, value, "", 0);
    if (!playing_ || engineItems_.empty()) {
        return;
    }
    engine_.stop();                 // arrêté sur la première piste : Lecture la joue, puis la suite
    cued_ = true;
}

void UsbController::acceptResume() {
    if (!savedResume_) {
        return;
    }
    const ResumeState resume = *savedResume_;
    savedResume_.reset();
    resumeUntil_ = TimePoint{};
    // Reprise 2 s avant la position enregistrée (EF-PLY-13)
    startPlayback(resume.scopeKind, resume.scopeValue, resume.trackPath,
                  std::max(0.0, resume.position - kResumeRewind), &resume);
}

void UsbController::applyModes() {
    engine_.setRepeat(repeat_);
    engine_.setShuffledTracks(shuffle_ == 1);
    orderDirty_ = true;
    if (engineItems_.empty() || scopeItems_.empty()) {
        return;
    }
    const EngineStatus status = engine_.status();
    if (status.state == EngineState::Stopped) {
        return;
    }
    // La piste entendue continue ; seule la suite change (EF-PLY-16)
    const size_t keep = std::min(status.index, engineItems_.size() - 1);
    const std::string current = engineItems_[keep].path;
    queue_.setPosition(static_cast<size_t>(std::max<std::ptrdiff_t>(
        0, static_cast<std::ptrdiff_t>(keep) - queueOffset_)));
    queue_.setModes(static_cast<ShuffleMode>(shuffle_), RepeatMode::Off);
    if (!queue_.current() || queue_.current()->path != current) {
        return;                                   // file désynchronisée : rien ne change
    }
    const std::vector<const QueueItem*> upcoming = queue_.upcoming(scopeItems_.size());
    std::vector<fs::path> tail;
    engineItems_.resize(keep + 1);
    for (const QueueItem* item : upcoming) {
        engineItems_.push_back(*item);
        tail.push_back(absolute(item->path));
    }
    queueOffset_ = static_cast<std::ptrdiff_t>(keep) -
                   static_cast<std::ptrdiff_t>(shuffle_ == 0 ? queue_.currentIndex() : queue_.position());
    engine_.replaceTail(keep, std::move(tail));
}

void UsbController::cycleShuffle() {
    shuffle_ = (shuffle_ + 1) % 3;
    applyModes();
}

void UsbController::cycleRepeat() {
    repeat_ = (repeat_ + 1) % 3;
    applyModes();
}

void UsbController::cycleReplayGain() {
    switch (replayGain_) {
        case ReplayGainMode::Auto: replayGain_ = ReplayGainMode::Track; break;
        case ReplayGainMode::Track: replayGain_ = ReplayGainMode::Album; break;
        case ReplayGainMode::Album: replayGain_ = ReplayGainMode::Off; break;
        case ReplayGainMode::Off: replayGain_ = ReplayGainMode::Auto; break;
    }
    ReplayGainSettings gain;
    gain.mode = replayGain_;
    gain.preampDb = services_.settings.preampDb;
    gain.untaggedDb = services_.settings.untaggedDb;
    engine_.setReplayGain(gain);
    static const char* const kNames[] = {"auto", "piste", "album", "arret"};
    services_.settings.replayGain = kNames[static_cast<int>(replayGain_)];
    if (!services_.settingsFile.empty()) {
        saveSettings(services_.settingsFile, services_.settings);
    }
}

void UsbController::handleEngineEvent(const EngineEvent& event) {
    switch (event.type) {
    case EngineEvent::Type::TrackStarted:
        currentIndex_ = event.index;
        if (event.index < engineItems_.size()) {
            const std::ptrdiff_t position = static_cast<std::ptrdiff_t>(event.index) - queueOffset_;
            if (position >= 0) {
                queue_.setPosition(static_cast<size_t>(position));
            }
        }
        applyAlbumEqualizer(event.index);
        saveResume();
        break;
    case EngineEvent::Type::TrackSkipped:
        if (event.reason == OpenResult::Unreadable && key_ && event.index < engineItems_.size() &&
            services_.store) {
            services_.store->setStatus(key_->id, engineItems_[event.index].path,
                                       TrackStatus::Unreadable);
        } else if (event.reason == OpenResult::NoAacDecoder) {
            showDecoderHelp();
        }
        break;
    case EngineEvent::Type::Finished:
        playing_ = false;
        engineItems_.clear();
        if (key_ && services_.store) {
            services_.store->clearResume(key_->id);
        }
        break;
    case EngineEvent::Type::Failed: {
        const size_t colon = event.message.find(" : ");
        showError(colon == std::string::npos ? event.message : event.message.substr(0, colon),
                  colon == std::string::npos ? std::string() : event.message.substr(colon + 3));
        break;
    }
    case EngineEvent::Type::NetworkLost:
        showError(message("erreur.reseau_indisponible"), message("erreur.reseau_reprise"));
        break;
    }
}

void UsbController::saveResume(bool withPosition) {
    if (!key_ || !services_.store || engineItems_.empty()) {
        return;
    }
    const EngineStatus status = engine_.status();
    const size_t index = std::min(status.index, engineItems_.size() - 1);
    ResumeState state;
    state.trackPath = engineItems_[index].path;
    state.position = withPosition ? std::floor(status.position) : 0;
    state.scopeKind = scopeKind_;
    state.scopeValue = scopeValue_;
    state.shuffle = shuffle_;
    state.repeat = repeat_;
    state.replayGain = static_cast<int>(replayGain_);
    state.seed = queue_.seed();
    state.volume = volume_;
    state.scopeSize = static_cast<uint32_t>(scopeItems_.size());
    state.orderPos = static_cast<uint32_t>(queue_.position());
    if (orderDirty_) {
        state.order = queue_.order();
    }
    services_.store->saveResume(key_->id, state, orderDirty_);
    services_.store->setMeta("volume", std::to_string(volume_));
    orderDirty_ = false;
    lastSave_ = now_;
}

// ---------------------------------------------------------------- navigation

void UsbController::openNavigation() {
    sourceList_ = false;
    nav_ = Navigation();
    nav_.active = true;
    nav_.mode = NavMode::Artists;
    nav_.level = 0;
    interactionAt_ = now_;
    refreshSnapshot(false);
    navRebuild();
}

void UsbController::closeNavigation() {
    nav_ = Navigation();
}

bool UsbController::sourceAccessible() const {
    if (!key_) {
        return false;
    }
    if (services_.sources) {
        for (const UsbKey& k : services_.sources->keys()) {
            if (k.id == key_->id) {
                return k.online;
            }
        }
        return false;
    }
    return key_->online;
}

// DOSS., appui court : le carrousel quand la source choisie est accessible, sinon le choix de la source
void UsbController::folderButton() {
    if (!sourceAccessible()) {
        openSourceList();
        return;
    }
    if (!openCarousel() && !scanning_) {
        openSourceList();                         // aucun album : le choix de la source
    }
}

// Liste des répertoires, placée sur celui de la piste en cours
void UsbController::openCurrentFolder() {
    if (engineItems_.empty()) {
        return;
    }
    const size_t index = std::min(engine_.status().index, engineItems_.size() - 1);
    const std::string path = engineItems_[index].path;
    refreshSnapshot(false);
    closeCarousel();
    sourceList_ = false;
    nav_ = Navigation();
    nav_.active = true;
    nav_.mode = NavMode::Folders;
    nav_.folder = parentOf(path);
    interactionAt_ = now_;
    navRebuild();
    for (size_t i = 0; i < nav_.entries.size(); ++i) {
        if (nav_.entries[i].kind == NavEntry::Kind::File && nav_.entries[i].value == path) {
            nav_.selected = static_cast<int>(i);
            break;
        }
    }
}

// Le carrousel sur le premier album (dans l'ordre du carrousel) ayant une piste sous `folder`
void UsbController::carouselAtFolder(const std::string& folder) {
    refreshSnapshot(false);
    std::string wanted;
    if (snapshot_) {
        const std::string prefix = folder.empty() ? std::string() : folder + "/";
        for (const ArtistEntry& artist : snapshot_->artists) {
            for (const uint32_t a : artist.albums) {
                for (const uint32_t t : snapshot_->albums[a].tracks) {
                    if (snapshot_->tracks[t].relPath.compare(0, prefix.size(), prefix) == 0) {
                        wanted = snapshot_->albums[a].key;
                        break;
                    }
                }
                if (!wanted.empty()) {
                    break;
                }
            }
            if (!wanted.empty()) {
                break;
            }
        }
    }
    if (!openCarousel()) {
        return;
    }
    if (!wanted.empty()) {
        carousel_.centerKey = wanted;
        carouselRebuild();
    }
}

void UsbController::navRebuild() {
    nav_.entries.clear();
    if (!snapshot_) {
        return;
    }
    const LibrarySnapshot& snap = *snapshot_;
    if (nav_.mode == NavMode::Artists) {
        if (nav_.level == 0) {
            nav_.entries.push_back({NavEntry::Kind::All, allKey(), ""});
            for (const ArtistEntry& artist : snap.artists) {
                nav_.entries.push_back({NavEntry::Kind::Artist, artist.name, artist.name});
            }
        } else if (nav_.level == 1) {
            nav_.entries.push_back({NavEntry::Kind::All, allArtist(), nav_.artist});
            for (const ArtistEntry& artist : snap.artists) {
                if (foldKey(artist.name) != foldKey(nav_.artist)) {
                    continue;
                }
                for (const uint32_t a : artist.albums) {
                    const AlbumEntry& album = snap.albums[a];
                    nav_.entries.push_back(
                        {NavEntry::Kind::Album,
                         album.title + (album.year > 0 ? " (" + std::to_string(album.year) + ")" : ""),
                         album.key});
                }
            }
        } else {
            for (const AlbumEntry& album : snap.albums) {
                if (album.key != nav_.albumKey) {
                    continue;
                }
                for (const uint32_t t : album.tracks) {
                    const ResolvedTrack& track = snap.tracks[t];
                    char number[16] = "  ";
                    if (track.track.value > 0) {
                        std::snprintf(number, sizeof(number), "%02d", track.track.value);
                    }
                    nav_.entries.push_back({NavEntry::Kind::Track,
                                            std::string(number) + " " + track.title.value,
                                            track.relPath});
                }
            }
        }
    } else {
        // Première ligne : « <parent> » remonte d'un niveau ; masqué à la racine de la clé
        if (!nav_.folder.empty()) {
            nav_.entries.push_back({NavEntry::Kind::Parent, message("navigation.parent"), parentOf(nav_.folder)});
        }
        const FolderListing listing = snap.folder(nav_.folder);
        for (const std::string& name : listing.folders) {
            nav_.entries.push_back({NavEntry::Kind::Folder, name + "/", joinPath(nav_.folder, name)});
        }
        for (const uint32_t t : listing.tracks) {
            const ResolvedTrack& track = snap.tracks[t];
            nav_.entries.push_back({NavEntry::Kind::File, track.title.value, track.relPath});
        }
    }
    const int count = static_cast<int>(nav_.entries.size());
    nav_.selected = count == 0 ? 0 : std::clamp(nav_.selected, 0, count - 1);
}

void UsbController::navMove(int delta) {
    const int count = static_cast<int>(nav_.entries.size());
    if (count == 0) {
        return;
    }
    nav_.selected = std::clamp(nav_.selected + delta, 0, count - 1);
    nav_.typed.clear();
}

void UsbController::navEnter() {
    if (nav_.entries.empty() || nav_.selected >= static_cast<int>(nav_.entries.size())) {
        return;
    }
    const NavEntry entry = nav_.entries[static_cast<size_t>(nav_.selected)];
    const auto descend = [&] {
        nav_.history.push_back(nav_.selected);
        nav_.selected = 0;
        nav_.typed.clear();
        navRebuild();
    };
    switch (entry.kind) {
    case NavEntry::Kind::All:
        if (nav_.mode == NavMode::Folders) {
            cuePlayback(ScopeKind::Folder, entry.value);
        } else if (nav_.level == 0) {
            cuePlayback(ScopeKind::Key, "");
        } else {
            cuePlayback(ScopeKind::Artist, entry.value);
        }
        break;
    case NavEntry::Kind::Artist:
        nav_.artist = entry.value;
        nav_.level = 1;
        descend();
        break;
    case NavEntry::Kind::Album:
        // L'album choisi : placé sur sa première piste, sans démarrer. Les pistes restent
        // accessibles par Préc. et Suiv., la lecture par Lecture
        nav_.albumKey = entry.value;
        cuePlayback(ScopeKind::Album, entry.value);
        break;
    case NavEntry::Kind::Track:
        startPlayback(ScopeKind::Album, nav_.albumKey, entry.value, 0);
        break;
    case NavEntry::Kind::Folder:
        // Entrer dans un répertoire en montre le contenu ; Lecture sur une piste lance l'album
        nav_.folder = entry.value;
        descend();
        break;
    case NavEntry::Kind::Parent:
        navUp();
        break;
    case NavEntry::Kind::File:
        startPlayback(ScopeKind::Folder, nav_.folder, entry.value, 0);
        break;
    }
}

void UsbController::navUp() {
    const bool atRoot = nav_.mode == NavMode::Artists ? nav_.level == 0 : nav_.folder.empty();
    if (atRoot) {
        closeNavigation();                        // quitte la navigation depuis le premier niveau
        return;
    }
    const std::string left = nav_.folder;
    if (nav_.mode == NavMode::Artists) {
        --nav_.level;
    } else {
        nav_.folder = parentOf(nav_.folder);
    }
    nav_.selected = nav_.history.empty() ? 0 : nav_.history.back();
    if (!nav_.history.empty()) {
        nav_.history.pop_back();
    }
    nav_.typed.clear();
    navRebuild();
    if (nav_.mode == NavMode::Folders) {
        for (size_t i = 0; i < nav_.entries.size(); ++i) {   // le répertoire quitté reste sélectionné
            if (nav_.entries[i].kind == NavEntry::Kind::Folder && nav_.entries[i].value == left) {
                nav_.selected = static_cast<int>(i);
                break;
            }
        }
    }
}

void UsbController::navType(char letter) {
    if (nav_.entries.empty()) {
        return;
    }
    if (now_ - nav_.typedAt >= cdpack::delays().usb.typedKeep) {
        nav_.typed.clear();
    }
    nav_.typed += letter;
    nav_.typedAt = now_;
    const std::string wanted = foldKey(nav_.typed);
    for (size_t i = 0; i < nav_.entries.size(); ++i) {
        if (nav_.entries[i].kind == NavEntry::Kind::All || nav_.entries[i].kind == NavEntry::Kind::Parent) {
            continue;
        }
        const std::string name = foldKey(nav_.entries[i].text);
        // Les numéros de piste de tête ne comptent pas dans la saisie
        std::string text = name;
        if (nav_.entries[i].kind == NavEntry::Kind::Track && text.size() > 3) {
            text = text.substr(3);
        }
        if (text.compare(0, wanted.size(), wanted) == 0) {
            nav_.selected = static_cast<int>(i);
            return;
        }
    }
}

// ---------------------------------------------------------------- vue

CoverAlbum UsbController::coverAlbumOf(const AlbumEntry& entry) const {
    CoverAlbum album;
    album.id = entry.key;
    album.artist = entry.artist;
    album.album = entry.title;
    album.year = entry.year;
    album.trackCount = static_cast<int>(entry.tracks.size());
    for (const uint32_t i : entry.tracks) {
        if (album.titles.size() < 40 && snapshot_ && i < snapshot_->tracks.size()) {
            album.titles.push_back(snapshot_->tracks[i].title.value);
        }
    }
    return album;
}

std::optional<CoverAlbum> UsbController::coverAlbumFor(const std::string& albumKey,
                                                       const std::string& firstTrack) const {
    CoverAlbum album;
    album.id = albumKey;
    if (snapshot_) {
        for (const AlbumEntry& entry : snapshot_->albums) {
            if (entry.key == albumKey) {
                return coverAlbumOf(entry);
            }
        }
    }
    // Hors de l'index (le scan n'est pas fini) : les étiquettes de la piste
    if (!firstTrack.empty()) {
        if (const ResolvedTrack* track = trackAt(firstTrack)) {
            album.artist = track->albumArtist.value.empty() ? track->artist.value : track->albumArtist.value;
            album.album = track->album.value;
            album.year = track->year.value;
            album.titles.push_back(track->title.value);
            return album;
        }
    }
    return std::nullopt;
}

void UsbController::sendOnlineCover() {
    if (coverService_ && onlineRequest_) {
        coverService_->request(*onlineRequest_, 0);
    }
}

// Pas d'installeur (Android) : l'adresse se saisit dès le lancement, et à chaque lancement tant
// qu'elle manque ou que la saisie a été remise à plus tard
void UsbController::askContactIfNeeded() {
    if (services_.contactPrompt && !services_.contactAsked && !contactTried_ &&
        !validContact(services_.settings.contact)) {
        contactTried_ = true;      // une seule fois par lancement
        askContact();
    }
}

void UsbController::askContact() {
    if (contactPending_) {
        return;                                       // une saisie est déjà ouverte
    }
    if (contactThread_.joinable()) {
        contactThread_.join();
    }
    ContactPromptText text;
    text.title = message("pochettes.saisie.titre");
    text.message = message("pochettes.saisie.message");
    text.hint = message("pochettes.saisie.indice");
    text.ok = message("pochettes.saisie.valider");
    text.cancel = message("pochettes.saisie.plus_tard");
    text.invalid = message("pochettes.saisie.invalide");
    auto pending = std::make_shared<ContactPending>();
    contactPending_ = pending;
    std::shared_ptr<IContactPrompt> prompt = services_.contactPrompt;
    std::function<void()> wake = hooks_.wake;
    contactThread_ = std::thread([pending, prompt, text, wake] {
        pending->address = prompt->ask(text);
        pending->done = true;
        if (wake) {
            wake();
        }
    });
}

void UsbController::finishContact() {
    if (!contactPending_ || !contactPending_->done) {
        return;
    }
    if (contactThread_.joinable()) {
        contactThread_.join();
    }
    const std::string address = contactPending_->address;
    contactPending_.reset();
    if (!validContact(address)) {
        return;                                       // remis à plus tard : redemandé au prochain lancement
    }
    applyContact(address);
}

void UsbController::applyContact(const std::string& address) {
    services_.settings.contact = address;
    if (services_.sources) {
        services_.sources->setContact(address);       // usb.json
    }
    makeCoverService();                               // le service lit l'adresse à sa création
    coverSettled_ = false;
    contactNoticeShown_ = false;
    if (key_ && !coverAlbum_.empty()) {
        sendOnlineCover();                            // l'album en cours cherche sa pochette tout de suite
    }
}

void UsbController::openContactInput() {
    contactInput_ = ContactInput{};
    contactInput_.active = true;
}

void UsbController::contactInputKey(const std::string& name) {
    if (name == "Escape") {
        finishContactInput(false);
    } else if (name == "Enter") {
        finishContactInput(true);
    } else if (name == "Backspace") {
        if (!contactInput_.text.empty()) {
            contactInput_.text.pop_back();
        }
        contactInput_.refused = false;
    } else if (name.size() == 1 && static_cast<unsigned char>(name[0]) > 0x20 &&
               static_cast<unsigned char>(name[0]) < 0x7F && contactInput_.text.size() < 120) {
        // Une adresse n'a que des caractères ASCII visibles ; la casse ne compte pas
        contactInput_.text += static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
        contactInput_.refused = false;
    }
}

void UsbController::finishContactInput(bool accept) {
    if (accept) {
        if (!validContact(contactInput_.text)) {
            contactInput_.refused = true;             // la saisie reste ouverte
            return;
        }
        applyContact(contactInput_.text);
    }
    contactInput_ = ContactInput{};
}

void UsbController::drainOnlineCovers() {
    std::vector<CoverResult> results;
    {
        std::lock_guard<std::mutex> lock(onlineMutex_);
        results.swap(onlineResults_);
    }
    for (CoverResult& result : results) {
        if (enricher_) {
            enricher_->settle(result);          // tous rangs : l'album affiché clôt aussi sa tâche
        }
        if (result.outcome == CoverOutcome::Found && !result.key.empty() && snapshot_) {
            // Une pochette vient d'arriver : l'album du carrousel qui l'attendait la recharge
            for (auto& [albumKey, art] : albumArt_) {
                if (art.state != AlbumArt::State::Missing) {
                    continue;
                }
                for (const AlbumEntry& entry : snapshot_->albums) {
                    if (entry.key == albumKey && cdp::coverKey(entry.artist, entry.title) == result.key) {
                        art.state = AlbumArt::State::Wanted;
                    }
                }
            }
        }
        if (result.contactRequired && !contactNoticeShown_) {
            // Une seule fois : « POCHETTES EN LIGNE : ADRESSE REQUISE » (EF-COV-10)
            contactNoticeShown_ = true;
            if (services_.contactPrompt) {
                // Android : plutôt qu'une erreur, la boîte de saisie de l'adresse est rouverte
                askContact();
                continue;
            }
            errorTitle_ = message("pochettes.titre");
            errorDetail_ = message("pochettes.adresse_requise");
            errorUntil_ = now_ + std::chrono::seconds(4);
        }
        if (result.priority != 0 || result.albumId != coverAlbum_ || coverSettled_ ||
            result.outcome != CoverOutcome::Found || result.image.empty()) {
            continue;                // un album voisin, un album déjà quitté, ou rien de trouvé
        }
        const auto decoded = decodeCover(reinterpret_cast<const uint8_t*>(result.image.data()), result.image.size());
        if (decoded) {
            cover_ = decoded;
            coverSettled_ = true;
            ++coverRevision_;
        }
    }
}

// Albums voisins dans la navigation : leurs pochettes sont cherchées d'avance, au plus 2 de
// chaque côté de la sélection (EF-COV-08)
void UsbController::prefetchNeighbourCovers() {
    if (!coverService_ || !nav_.active || nav_.mode != NavMode::Artists || nav_.level != 1) {
        neighbourKey_.clear();
        return;
    }
    std::string key;
    std::vector<std::string> wanted;
    for (int offset = -2; offset <= 2; ++offset) {
        const int at = nav_.selected + offset;
        if (at < 0 || at >= static_cast<int>(nav_.entries.size()) ||
            nav_.entries[static_cast<size_t>(at)].kind != NavEntry::Kind::Album) {
            continue;
        }
        wanted.push_back(nav_.entries[static_cast<size_t>(at)].value);
        key += wanted.back() + '\n';
    }
    if (key == neighbourKey_) {
        return;
    }
    neighbourKey_ = key;
    for (const std::string& albumKey : wanted) {
        if (albumKey != coverAlbum_) {
            if (const auto album = coverAlbumFor(albumKey, std::string())) {
                coverService_->request(*album, 1);
            }
        }
    }
}

void UsbController::updateCover(bool active, size_t index) {
    // Résultat du chargeur local
    if (const auto result = coverLoader_.take(); result && !coverAlbum_.empty()) {
        if (result->found) {
            cover_ = result->image;      // sans demande en cours, un résultat tardif est ignoré
            coverSettled_ = true;
            ++coverRevision_;
        } else {
            // Aucune image locale : pochette générique, puis le cache commun et MusicBrainz
            if (cover_) {
                cover_.reset();
                ++coverRevision_;
            }
            sendOnlineCover();
        }
    }
    drainOnlineCovers();
    sendBackground();
    if (!active || index >= engineItems_.size()) {
        if (!coverAlbum_.empty()) {
            coverAlbum_.clear();
            onlineRequest_.reset();
            coverSettled_ = false;
            if (cover_) {
                cover_.reset();
                ++coverRevision_;
            }
        }
        prefetchNeighbourCovers();
        return;
    }
    prefetchNeighbourCovers();
    // Une demande par album : la pochette suit l'album, pas chaque piste
    const QueueItem& item = engineItems_[index];
    const std::string album = !item.albumKey.empty() ? item.albumKey : item.path.substr(0, item.path.rfind('/'));
    if (album == coverAlbum_) {
        return;
    }
    coverAlbum_ = album;
    coverSettled_ = false;
    onlineRequest_ = coverAlbumFor(album, item.path);
    if (onlineRequest_) {
        onlineRequest_->id = album;
    }
    if (services_.settings.localCovers) {
        coverLoader_.request(absolute(item.path));
    } else {
        if (cover_) {
            cover_.reset();
            ++coverRevision_;
        }
        sendOnlineCover();        // les étapes locales sont désactivées (EF-COV-01)
    }
}

void UsbController::buildView() {
    UsbView v;
    v.power = power_;
    v.volume = volume_;
    v.muted = muted_;
    v.volumeShown = power_ && now_ < volumeUntil_;
    v.shuffle = shuffle_;
    v.repeat = repeat_;
    v.replayGain = replayGainWord(replayGain_);
    v.hasKey = key_.has_value();
    if (key_) {
        v.keyId = key_->id;
        v.keyName = key_->label;
        v.keyKind = key_->kind;
        v.keyOnline = key_->online;
    }
    v.scanning = scanning_;
    if (snapshot_) {
        v.trackCount = snapshot_->trackCount();
        v.albumCount = snapshot_->albums.size();
    }
    v.totalSeconds = totalSeconds_;
    if (scanning_) {
        v.trackCount = std::max<size_t>(v.trackCount, scanFiles_);
    }

    const EngineStatus status = engine_.status();
    if (status.state != EngineState::Stopped) {
        cued_ = false;              // la lecture a démarré
    }
    const bool active = (status.state != EngineState::Stopped || cued_) && !engineItems_.empty();
    if (active && status.index < engineItems_.size()) {
        const ResolvedTrack* track = trackAt(engineItems_[status.index].path);
        v.number = static_cast<int>(status.index) + 1;
        v.total = static_cast<int>(engineItems_.size());
        v.position = status.position;
        v.duration = status.info.duration;
        v.paused = status.state == EngineState::Paused || cued_;
        v.transport = !power_                                       ? cdp::TransportState::Stopped
                      : (status.state == EngineState::Paused || cued_) ? cdp::TransportState::Paused
                      : status.state == EngineState::Playing            ? cdp::TransportState::Playing
                                                                        : cdp::TransportState::Stopped;
        v.format = formatLabel(status.info);
        if (track) {
            v.artist = track->artist.value;
            v.title = track->title.value;
            v.album = track->album.value;
        } else {
            v.title = fileName(engineItems_[status.index].path);
        }
        // Toute la file, piste en cours comprise, pour la liste des pistes de la façade Android :
        // la piste en cours est en surbrillance et la liste défile pour la garder visible
        constexpr size_t kUpcoming = 500;
        if (status.index != queueScrollTrack_) {
            queueScrollTrack_ = status.index;
            queueScroll_ = static_cast<int>(status.index) > 0 ? static_cast<int>(status.index) - 1 : 0;
        }
        for (size_t i = 0; i < engineItems_.size() && v.upcoming.size() < kUpcoming; ++i) {
            UpcomingView next;
            next.number = static_cast<int>(i) + 1;
            next.current = i == status.index;
            if (const ResolvedTrack* other = trackAt(engineItems_[i].path)) {
                next.title = other->title.value;
                next.duration = other->duration;
            }
            if (next.title.empty()) {
                next.title = fileName(engineItems_[i].path);
            }
            v.upcoming.push_back(std::move(next));
        }
        queueScroll_ = std::clamp(queueScroll_, 0, std::max(0, static_cast<int>(v.upcoming.size()) - 1));
        v.queueScroll = queueScroll_;
    }
    updateCover(active, status.index);
    v.cover = cover_;
    v.coverRevision = coverRevision_;
    updateCarouselArt();
    fillCarouselView(v);
    if (enricher_) {
        v.coverJobsTotal = enricher_->total();
        v.coverJobsDone = enricher_->done();
    }
    // Spectre du son réellement entendu, à la cadence de l'afficheur
    if (active && status.state == EngineState::Playing) {
        if (spectrum_.empty() || now_ - spectrumAt_ >= cdpack::delays().usb.spectrum) {
            spectrum_ = engine_.spectrum(kSpectrumBands, kSpectrumRows);
            spectrumAt_ = now_;
        }
        v.spectrum = spectrum_;
        const auto levels = engine_.levels();
        v.levelLeft = levels[0];
        v.levelRight = levels[1];
    } else {
        spectrum_.clear();
    }
    if (key_ && v.scopeArtist.empty()) {
        v.scopeArtist = scopeKind_ == ScopeKind::Artist ? scopeValue_ : key_->label;
    }

    // Boutons
    for (const char* name : {"previous", "play", "next", "stop", "source", "power", "shuffle",
                             "repeat", "navigate", "switch:radio", "switch:cd", "switch:usb",
                             "bluetooth", "mute", "eq"}) {
        ButtonView b;
        b.pressed = pressed_ == name;
        // Seul Power répond appareil éteint, avec les boutons de choix d'appareil (§E1)
        b.enabled = power_ || std::string(name) == "power" ||
                    std::string(name).rfind("switch:", 0) == 0;
        v.buttons[name] = b;
    }
    v.buttons["shuffle"].on = power_ && shuffle_ != 0;
    v.buttons["repeat"].on = power_ && repeat_ != 0;
    v.buttons["navigate"].on = power_ && nav_.active;
    v.buttons["play"].on = power_ && status.state == EngineState::Playing;
    v.buttons["power"].on = power_;
    v.buttons["source"].on = power_;        // onglet USB de la façade Android : l'appareil en cours
    v.buttons["mute"].on = power_ && muted_;

    // Navigation
    if (nav_.active) {
        static const char* const kLevels[] = {"navigation.niveau.artistes", "navigation.niveau.albums",
                                              "navigation.niveau.pistes"};
        v.navLevel = message(nav_.mode == NavMode::Folders ? "navigation.niveau.dossiers" : kLevels[nav_.level]);
        v.navCount = static_cast<int>(nav_.entries.size());
        v.navPosition = nav_.entries.empty() ? 0 : nav_.selected + 1;
        // La fenêtre commence à l'élément sélectionné : la suite est affichée dessous
        const int first = nav_.selected;
        for (int i = first; i < std::min(v.navCount, first + kNavWindow); ++i) {
            v.navEntries.push_back(nav_.entries[static_cast<size_t>(i)].text);
        }
        v.navSelected = 0;
        v.navTyped = upper(nav_.typed);
    }
    if (sourceList_) {
        v.sources = sourceEntries_;
        v.sourceSelected = sourceSelected_;
    }
    if (bluetooth_.visible()) {
        v.btEntries = bluetooth_.view().names;
        v.btSelected = bluetooth_.view().selected;
        v.btLoading = bluetooth_.view().loading;
    }

    if (keyMenu_.open) {
        v.menuEntries = keyMenu_.entries;
        v.menuSelected = keyMenu_.selected;
        v.menuKeyName = keyMenu_.label;
    }
    if (rename_.active) {
        v.renameText = rename_.text;
    }
    if (contactInput_.active) {
        v.contactTitle = message("pochettes.saisie.titre");
        v.contactMessage = message("pochettes.saisie.message");
        v.contactInvalid = message("pochettes.saisie.invalide");
        v.contactText = contactInput_.text;
        v.contactRefused = contactInput_.refused;
    }
    if (helpOpen_) {
        v.helpLines = helpLines_;
        v.helpNotice = contactPopup_;
    }
    // Écran
    const bool error = errorUntil_ != TimePoint{} && now_ < errorUntil_;
    if (error) {
        v.errorTitle = errorTitle_;
        v.errorDetail = errorDetail_;
    }
    if (resumeUntil_ != TimePoint{} && savedResume_) {
        if (const ResolvedTrack* t = trackAt(savedResume_->trackPath)) {
            v.resumeTitle = t->title.value;
        } else {
            // Piste disparue de l'index : son nom de fichier, sans dossier ni extension
            std::string name = savedResume_->trackPath;
            name = name.substr(name.rfind('/') == std::string::npos ? 0 : name.rfind('/') + 1);
            v.resumeTitle = name.substr(0, name.rfind('.'));
        }
        v.resumePosition = savedResume_->position;
    }
    if (!power_) {
        v.screen = Screen::Standby;
    } else if (contactInput_.active) {
        v.screen = Screen::Contact;
    } else if (helpOpen_) {
        v.screen = Screen::DecoderHelp;
    } else if (error) {
        v.screen = Screen::Error;
    } else if (rename_.active) {
        v.screen = Screen::Rename;
    } else if (keyMenu_.open) {
        v.screen = Screen::SourceMenu;
    } else if (bluetooth_.visible()) {
        v.screen = Screen::Bluetooth;
    } else if (sourceList_) {
        v.screen = Screen::SourceSelect;
    } else if (nav_.active) {
        v.screen = Screen::Navigation;
    } else if (carousel_.open) {
        v.screen = Screen::Carousel;
    } else if (resumeUntil_ != TimePoint{} && savedResume_ && !v.resumeTitle.empty()) {
        v.screen = Screen::Resume;
    } else if (!key_) {
        v.screen = Screen::NoKey;
    } else if (active) {
        v.screen = Screen::Playing;
    } else if (scanning_ && v.trackCount == 0) {
        v.screen = Screen::Scanning;
    } else {
        v.screen = Screen::Stopped;
    }
    // Voyant d'activité (EF-UI-01)
    if (!power_ || !key_) {
        v.led = LedState::Off;
    } else if (error) {
        v.led = LedState::Error;
    } else if (scanning_) {
        v.led = LedState::Blink;
    } else {
        v.led = LedState::Steady;
    }
    v.bluetooth = bluetooth_.view().connected;
    view_ = std::move(v);
}

// ---------------------------------------------------------------- carrousel (issue #25)

bool UsbController::openCarousel() {
    refreshSnapshot(false);
    closeNavigation();
    sourceList_ = false;
    carousel_ = Carousel{};
    carousel_.open = true;
    carouselRebuild();
    if (carousel_.albums.empty()) {
        carousel_ = Carousel{};                       // pas encore d'album
        return false;
    }
    // L'album en cours, s'il y en a un, est au centre
    if (!scopeItems_.empty() && scopeKind_ == ScopeKind::Album) {
        carousel_.centerKey = scopeValue_;
        carouselRebuild();
    }
    interactionAt_ = now_;
    return true;
}

void UsbController::closeCarousel() {
    carousel_ = Carousel{};
    carouselRequests_.clear();
}

void UsbController::carouselRebuild() {
    carousel_.albums.clear();
    if (!snapshot_) {
        return;
    }
    // Ordre de la navigation : artistes, puis leurs albums
    for (const ArtistEntry& artist : snapshot_->artists) {
        for (const uint32_t a : artist.albums) {
            carousel_.albums.push_back(a);
        }
    }
    const int count = static_cast<int>(carousel_.albums.size());
    if (!carousel_.centerKey.empty()) {
        for (int i = 0; i < count; ++i) {
            if (snapshot_->albums[carousel_.albums[static_cast<size_t>(i)]].key == carousel_.centerKey) {
                carousel_.position = i;
                break;
            }
        }
    }
    carousel_.position = count == 0 ? 0 : std::clamp(carousel_.position, 0, count - 1);
    if (const AlbumEntry* center = carouselAlbum(carousel_.position)) {
        carousel_.centerKey = center->key;
    }
}

const AlbumEntry* UsbController::carouselAlbum(int position) const {
    if (!snapshot_ || position < 0 || position >= static_cast<int>(carousel_.albums.size())) {
        return nullptr;
    }
    const uint32_t index = carousel_.albums[static_cast<size_t>(position)];
    return index < snapshot_->albums.size() ? &snapshot_->albums[index] : nullptr;
}

void UsbController::carouselMove(int delta) {
    const int count = static_cast<int>(carousel_.albums.size());
    if (count == 0 || delta == 0) {
        return;
    }
    carousel_.position = std::clamp(carousel_.position + delta, 0, count - 1);
    if (const AlbumEntry* center = carouselAlbum(carousel_.position)) {
        carousel_.centerKey = center->key;
    }
    interactionAt_ = now_;
}

// L'album central : sa file est chargée, arrêtée sur sa première piste ; l'écran de lecture
// montre sa pochette et la liste de ses titres, Lecture le joue
void UsbController::carouselEnter() {
    const AlbumEntry* album = carouselAlbum(carousel_.position);
    if (!album) {
        return;
    }
    const std::string key = album->key;
    closeCarousel();
    startPlayback(ScopeKind::Album, key, "", 0);       // l'album s'affiche et son premier titre démarre
}

// Une lettre : premier album dont l'artiste commence par elle, après le centre
void UsbController::carouselType(char letter) {
    const int count = static_cast<int>(carousel_.albums.size());
    const char wanted = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    for (int step = 1; step <= count; ++step) {
        const int at = (carousel_.position + step) % count;
        const AlbumEntry* album = carouselAlbum(at);
        const std::string folded = album ? foldKey(album->artist) : std::string();
        if (!folded.empty() && folded[0] == wanted) {
            carouselMove(at - carousel_.position);
            return;
        }
    }
}

bool UsbController::carouselCommand(const std::string& name) {
    if (!carousel_.open) {
        return false;
    }
    if (name == "play") {
        carouselEnter();
    } else if (name == "stop") {
        closeCarousel();
    } else if (name == "next" || name == "carousel:next") {
        carouselMove(1);
    } else if (name == "previous" || name == "carousel:previous") {
        carouselMove(-1);
    } else if (name == "navigate") {
        closeCarousel();                              // fin du cycle DOSS. : écran de lecture
    } else if (name.rfind("carousel:item:", 0) == 0) {
        const int offset = std::atoi(name.c_str() + 14);
        if (offset == 0) {
            carouselEnter();
        } else {
            carouselMove(offset);
        }
    } else if (name == "carousel") {
        closeCarousel();                              // un toucher sur le fond ferme le carrousel
    } else {
        return false;
    }
    return true;
}

// Pochettes des albums visibles : chargées une fois, hors du fil de rendu ; l'album central
// (rang 0) et ses voisins immédiats (rang 1) sans pochette sont aussi demandés au service, avant
// l'enrichissement de fond : ainsi un album d'une nouvelle source montre vite sa pochette
void UsbController::updateCarouselArt() {
    if (artLoader_) {
        for (AlbumArtLoader::Result& result : artLoader_->take()) {
            const auto it = albumArt_.find(result.albumKey);
            if (it == albumArt_.end()) {
                continue;
            }
            it->second.state = result.image ? AlbumArt::State::Found : AlbumArt::State::Missing;
            if (result.image) {
                it->second.image = std::move(result.image);
                it->second.revision = ++artRevision_;
            }
        }
    }
    if (!carousel_.open || !artLoader_ || !snapshot_) {
        return;
    }
    std::unordered_set<std::string> visible;
    for (int offset = -kCarouselArtSide2; offset <= kCarouselArtSide2; ++offset) {
        const AlbumEntry* album = carouselAlbum(carousel_.position + offset);
        if (!album) {
            continue;
        }
        visible.insert(album->key);
        AlbumArt& art = albumArt_[album->key];
        if (art.state == AlbumArt::State::Wanted) {
            art.state = AlbumArt::State::Loading;
            AlbumArtLoader::Request request;
            request.albumKey = album->key;
            request.coverKey = cdp::coverKey(album->artist, album->title);
            if (services_.settings.localCovers && !album->tracks.empty() &&
                album->tracks[0] < snapshot_->tracks.size()) {
                request.firstTrack = absolute(snapshot_->tracks[album->tracks[0]].relPath);
            }
            artLoader_->request(std::move(request));
        }
    }
    artLoader_->keepOnly(visible);
    // Les albums sortis de la vue libèrent leur image ; une demande en cours se termine
    for (auto it = albumArt_.begin(); it != albumArt_.end();) {
        if (!visible.count(it->first) && it->second.state != AlbumArt::State::Loading) {
            it = albumArt_.erase(it);
        } else {
            ++it;
        }
    }
    std::string requests;
    std::vector<std::pair<const AlbumEntry*, int>> missing;   // album, rang
    for (int offset = -1; offset <= 1; ++offset) {
        const AlbumEntry* album = carouselAlbum(carousel_.position + offset);
        const auto art = album ? albumArt_.find(album->key) : albumArt_.end();
        if (art != albumArt_.end() && art->second.state == AlbumArt::State::Missing) {
            requests += album->key + '\n';
            missing.push_back({album, offset == 0 ? 0 : 1});
        }
    }
    if (requests != carouselRequests_ && coverService_) {
        carouselRequests_ = requests;
        for (const auto& [album, rank] : missing) {
            coverService_->request(coverAlbumOf(*album), rank);
        }
    }
}

void UsbController::fillCarouselView(UsbView& v) const {
    v.carousel.open = carousel_.open;
    if (!carousel_.open) {
        return;
    }
    v.carousel.position = carousel_.position;
    v.carousel.count = static_cast<int>(carousel_.albums.size());
    for (int offset = -kCarouselArtSide2; offset <= kCarouselArtSide2; ++offset) {
        const AlbumEntry* album = carouselAlbum(carousel_.position + offset);
        if (!album) {
            continue;
        }
        CarouselItemView item;
        item.offset = offset;
        item.albumKey = album->key;
        item.artist = album->artist;
        item.album = album->title;
        const auto art = albumArt_.find(album->key);
        if (art != albumArt_.end() && art->second.image) {
            item.art = art->second.image;
            item.artRevision = art->second.revision;
        }
        v.carousel.items.push_back(std::move(item));
    }
}

} // namespace cdpusb
