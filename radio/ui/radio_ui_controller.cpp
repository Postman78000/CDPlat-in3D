#include "plugins/common/ui_pack/delays.h"
#include "radio_ui_controller.h"

#include "radio/text.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/key_bindings.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace webradio {

namespace {

const char* const kDash = "\xE2\x80\x94";          // —
const char* const kSeparator = " \xC2\xB7 ";       // ·
const char* const kLeftArrow = " \xE2\x86\x90 ";   // ←

constexpr RadioUiController::TimePoint kNever{};

const char* const kCommands[] = {"power", "cd",   "usb",  "country", "previous", "next",
                                 "play",  "stop", "mute", "bluetooth", "search", "eq", "radio", "genre"};

// Nombre maximal de lettres saisies pour la recherche
constexpr size_t kSearchLength = 24;
const std::string kGenreCancel = "<annuler>";   // code de l'entrée « Annuler » de la liste des genres

int presetIndex(const std::string& target) {
    // « preset1 » à « preset64 »
    if (target.size() < 7 || target.size() > 8 || target.compare(0, 6, "preset") != 0 || target[6] == '0') {
        return -1;
    }
    int number = 0;
    for (size_t i = 6; i < target.size(); ++i) {
        if (target[i] < '0' || target[i] > '9') {
            return -1;
        }
        number = number * 10 + (target[i] - '0');
    }
    return number >= 1 && number <= kPresets ? number - 1 : -1;
}

// Majuscules ASCII et latines accentuées, pour l'afficheur
std::string upperText(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size()) {
            unsigned char next = static_cast<unsigned char>(text[i + 1]);
            if (next >= 0xA0 && next <= 0xBE && next != 0xB7) {
                next = static_cast<unsigned char>(next - 0x20);
            }
            out += static_cast<char>(c);
            out += static_cast<char>(next);
            ++i;
        } else {
            out += static_cast<char>(c < 0x80 ? std::toupper(c) : c);
        }
    }
    return out;
}

std::string firstTags(const Station& station) {
    std::string out;
    int count = 0;
    for (const std::string& tag : station.tagList()) {
        out += (count ? kSeparator : "") + upperText(tag);
        if (++count == 3) {
            break;
        }
    }
    return out;
}

std::string duration(double seconds) {
    const long total = static_cast<long>(seconds);
    char text[32];
    if (total >= 3600) {
        std::snprintf(text, sizeof(text), "%ld:%02ld:%02ld", total / 3600, total / 60 % 60,
                      total % 60);
    } else {
        std::snprintf(text, sizeof(text), "%02ld:%02ld", total / 60, total % 60);
    }
    return text;
}

std::string frequency(int rate) {
    if (rate % 1000 == 0) {
        return cdpack::text("tuner.afficheur.frequence", {{"valeur", std::to_string(rate / 1000)}});
    } else {
        return cdpack::text("tuner.afficheur.frequence_decimale",
                            {{"entier", std::to_string(rate / 1000)}, {"decimale", std::to_string(rate % 1000 / 100)}});
    }
}

} // namespace

RadioUiController::RadioUiController(IRadioBackend& backend, RadioSettings settings,
                                     RadioHooks hooks)
    : backend_(backend), settings_(std::move(settings)), hooks_(std::move(hooks)),
      saved_(backend.loadState()) {
    selected_ = saved_.lastStation;
    // Le volume de l'appareil prime sur celui qui a été enregistré
    systemVolume_ = cdp::VolumeLink(hooks_.systemVolume);
    if (!systemVolume_.follow(saved_.volume) && cdp::startVolume() >= 0) {
        saved_.volume = cdp::startVolume();
    }
    saved_.volume = std::min(saved_.volume, cdp::volumeLimit());
    backend_.setVolume(systemVolume_.gain(saved_.volume));
    backend_.setMuted(saved_.muted);
}

RadioUiController::~RadioUiController() { flush(); }

void RadioUiController::enqueueInput(const RadioInput& input) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    inputs_.push_back(input);
}

std::string RadioUiController::activeCountry() const {
    return saved_.activeCountry.empty() ? settings_.preferredCountry : saved_.activeCountry;
}

void RadioUiController::changed() {
    if (dirtySince_ == kNever) {
        dirtySince_ = now_;
    }
}

void RadioUiController::flush() {
    if (dirtySince_ != kNever) {
        backend_.saveState(saved_);
        dirtySince_ = kNever;
    }
}

void RadioUiController::showMessage(const std::string& text) {
    message_ = text;
    messageUntil_ = now_ + cdpack::delays().tuner.message;
    volumeUntil_ = kNever;
}

// ------------------------------------------------------------------ marche
void RadioUiController::powerOn(bool resume) {
    if (power_) {
        return;
    }
    power_ = true;
    pressed_.clear();
    splashUntil_ = now_ + cdpack::delays().tuner.splash;
    resumeAfterSplash_ = resume && saved_.autoResume && saved_.lastStation.has_value();
    if (resume && saved_.lastStation) {
        selected_ = saved_.lastStation;
    }
    state_ = StreamState::Stopped;
    if (band_.country != activeCountry() || band_.empty()) {
        loadBand();
    }
    if (selected_) {
        logoUuid_.clear();
        select(*selected_);
    }
    if (hooks_.powerChanged) {
        hooks_.powerChanged(true);
    }
}

void RadioUiController::powerOff() {
    if (!power_) {
        return;
    }
    power_ = false;
    stopPlayback();
    closeBluetooth();
    popup_.visible = false;
    closeSearch();
    filterActive_ = false;
    filtered_.clear();
    decoderPopup_ = false;
    pressed_.clear();
    message_.clear();
    splashUntil_ = kNever;
    resumeAfterSplash_ = false;
    messageUntil_ = volumeUntil_ = recordUntil_ = kNever;
    spectrum_.clear();
    snapshot_ = {};
    flush();
    if (hooks_.powerChanged) {
        hooks_.powerChanged(false);
    }
}

void RadioUiController::loadBand() {
    bandLoading_ = true;
    bandOffline_ = false;
    backend_.requestBand(activeCountry());
}

// ------------------------------------------------------------------ boucle
// Miniatures des mémoires : le logo de chaque station mémorisée, demandé une fois
void RadioUiController::askThumbnails() {
    for (const std::optional<Station>& stored : saved_.presets) {
        if (stored && !stored->uuid.empty() && !logos_.count(stored->uuid) &&
            thumbnailAsked_.insert(stored->uuid).second) {
            backend_.requestThumbnail(*stored);
        }
    }
}

void RadioUiController::tick(TimePoint now) {
    now_ = now;
    bluetooth_.tick(now);
    syncBluetooth();
    if (bluetooth_.takeFailure()) {
        showMessage(cdpack::text("tuner.afficheur.echec_bluetooth"));
    }
    askThumbnails();
    followSystemVolume();
    for (const RadioEvent& event : backend_.takeEvents()) {
        handle(event);
    }
    std::deque<RadioInput> inputs;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        inputs.swap(inputs_);
    }
    for (const RadioInput& input : inputs) {
        handle(input);
    }
    moveInstruments();
    if (!power_) {
        if (dirtySince_ != kNever && now_ - dirtySince_ >= cdpack::delays().tuner.save) {
            flush();
        }
        return;
    }

    const int preset = presetIndex(pressed_);
    if (preset >= 0 && !longPressDone_ && now_ - pressedAt_ >= cdpack::delays().tuner.longPress) {
        longPressDone_ = true;
        store(preset);
    }
    if (splashUntil_ != kNever && now_ >= splashUntil_) {
        splashUntil_ = kNever;
        if (resumeAfterSplash_) {
            resumeAfterSplash_ = false;
            tune();
        }
    }
    if (tuneAt_ != kNever && now_ >= tuneAt_) {
        tune();
    }
    if (dirtySince_ != kNever && now_ - dirtySince_ >= cdpack::delays().tuner.save) {
        flush();
    }
    snapshot_ = backend_.snapshot();
    spectrum_ = backend_.spectrumLevels();
}

void RadioUiController::moveInstruments() {
    const double elapsed = needlesAt_ == kNever
                               ? 0.0
                               : std::chrono::duration<double>(now_ - needlesAt_).count();
    needlesAt_ = now_;
    // À l'arrêt, en pause et en veille, les aiguilles retombent avec leur inertie
    const std::array<double, 2> levels =
        power_ && wantPlay_ ? backend_.vuLevels() : std::array<double, 2>{-120.0, -120.0};
    needles_[0].advance(levels[0], elapsed);
    needles_[1].advance(levels[1], elapsed);
    // En veille, l'aiguille d'accord reste où elle est
    const int index = selected_ ? band_.indexOf(selected_->uuid) : -1;
    if (power_ && index >= 0) {
        dial_.advance(band_.size() > 1 ? static_cast<double>(index) / (band_.size() - 1) : 0.5,
                      elapsed);
    }
}

void RadioUiController::handle(const RadioEvent& event) {
    switch (event.type) {
        case RadioEvent::Type::StreamState:
            state_ = event.state;
            break;
        case RadioEvent::Type::StreamInfo:
            info_ = event.info;
            break;
        case RadioEvent::Type::Title:
            streamTitle_ = event.text;
            break;
        case RadioEvent::Type::BandLoaded:
            if (event.band.country != activeCountry()) {
                break;
            }
            bandLoading_ = false;
            bandOffline_ = event.source == Source::None;
            band_ = event.band;
            if (!selected_ && !band_.empty()) {
                select(band_.stations.front());
            }
            if (popup_.visible && popup_.genreMode) {
                fillGenres();                // la liste attendait les genres de la bande
            }
            break;
        case RadioEvent::Type::FullListLoaded:
            if (event.band.country == activeCountry()) {
                fullList_ = event.band.stations;
                fullListCountry_ = event.band.country;
                fullListLoading_ = false;
                if (searchOpen_) {
                    refreshMatches();
                }
            }
            break;
        case RadioEvent::Type::CountriesLoaded:
            countries_ = event.countries;
            countriesLoaded_ = event.source != Source::None;
            if (popup_.visible) {
                fillCountries();
            }
            break;
        case RadioEvent::Type::LogoLoaded:
            if (logos_.size() > kPresets + 40) {
                logos_.clear();                 // borne du cache ; les mémoires sont redemandées
                thumbnailAsked_.clear();
            }
            logos_[event.text] = std::make_shared<const std::string>(event.data);
            if (event.text == logoUuid_) {
                logo_ = event.data;
            }
            break;
        case RadioEvent::Type::DecoderMissing:
            decoderLines_ = event.lines;
            if (power_ && !decoderShown_) {
                decoderShown_ = true;
                decoderPopup_ = true;
                popup_.visible = false;
            }
            break;
        case RadioEvent::Type::Network:
            network_ = event.network;
            break;
    }
}

// ------------------------------------------------------------------ entrées
void RadioUiController::handle(const RadioInput& input) {
    if (input.type == RadioInput::Type::Key) {
        key(input);
        return;
    }
    // En veille, seuls le bouton de marche et les boutons de choix d'appareil répondent (§3.9, §E1)
    const bool selector = input.text == "cd" || input.text == "usb" || input.text == "radio";
    if (!power_ && input.text != "power" && !selector && input.type != RadioInput::Type::PointerCancel) {
        return;
    }
    switch (input.type) {
        case RadioInput::Type::PointerDown:
            pointerDown(input.text);
            break;
        case RadioInput::Type::PointerUp:
            pointerUp(input.text);
            break;
        case RadioInput::Type::PointerCancel:
            pressed_.clear();
            break;
        case RadioInput::Type::StationSteps:
            if (!decoderPopup_) {
                stationSteps(input.index);
            }
            break;
        case RadioInput::Type::VolumeDelta:
            if (!decoderPopup_ && !popup_.visible && !searchOpen_) {
                changeVolume(input.index);
            }
            break;
        case RadioInput::Type::ListSelect:
            if (popup_.visible) {
                chooseCountry(input.index);
            }
            break;
        case RadioInput::Type::ListScroll:
            if (searchOpen_) {
                searchStep(input.index);
            } else if (popup_.visible) {
                moveCountry(input.index);
            }
            break;
        case RadioInput::Type::Key:
            break;
    }
}

void RadioUiController::pointerDown(const std::string& target) {
    pressed_ = target;
    pressedAt_ = now_;
    longPressDone_ = false;
}

void RadioUiController::pointerUp(const std::string& target) {
    const bool same = !pressed_.empty() && pressed_ == target;
    const bool longDone = longPressDone_;
    pressed_.clear();
    longPressDone_ = false;
    if (same && !longDone) {
        activate(target);
    }
}

void RadioUiController::activate(const std::string& target) {
    if (target == "power") {
        if (power_) {
            powerOff();
        } else {
            powerOn();
        }
        return;
    }
    if (!power_) {
        // Les boutons de choix d'appareil restent cliquables appareil éteint : l'hôte affiche
        // l'appareil choisi et le met sous tension, sans lecture (cahier §E1)
        if ((target == "cd" || target == "usb" || target == "radio") && hooks_.switchSource) {
            hooks_.switchSource(target);
        }
        return;
    }
    if (decoderPopup_) {
        if (target == "ok" || target == "stop" || target == "play") {
            decoderPopup_ = false;
        }
        return;
    }
    if (searchOpen_) {
        // Mêmes touches que pour les pays : naviguer, valider ou annuler
        if (target.rfind("cle:", 0) == 0) {
            searchPress(target.substr(4));
        } else if (target == "previous") {
            searchStep(-1);
        } else if (target == "next") {
            searchStep(1);
        } else if (target == "play" || target == "ok") {
            searchValidate();
        } else if (target == "stop" || target == "search" || target == "country" ||
                   target == "bluetooth" || target == "genre") {
            closeSearch();
        }
        return;
    }
    if (target == "cd" || target == "usb") {
        closeBluetooth();
        popup_.visible = false;
        if (hooks_.switchSource) {
            hooks_.switchSource(target);
        }
        return;
    }
    if (popup_.visible) {
        // Mêmes touches pour naviguer, valider ou annuler (§3.2)
        if (target == "previous") {
            moveCountry(-1);
        } else if (target == "next") {
            moveCountry(1);
        } else if (target == "play" || target == "ok") {
            chooseCountry(popup_.selected);
        } else if (target == "stop" || target == "country" || target == "bluetooth" ||
                   target == "genre") {
            closeCountries();
        }
        return;
    }
    if (target == "radio") {
        return;                          // bouton de l'appareil en cours : déjà affiché et allumé
    }
    if (target == "bluetooth") {
        openBluetooth();
        return;
    }
    if (target == "search") {
        openSearch();
        return;
    }
    if (target == "genre") {
        openGenres();
        return;
    }
    if (target == "eq") {
        // La fenêtre de l'égaliseur appartient à l'hôte, comme la bascule d'appareil
        if (hooks_.switchSource) {
            hooks_.switchSource("eq");
        }
        return;
    }
    const int preset = presetIndex(target);
    if (preset >= 0) {
        recall(preset);
    } else if (target == "country") {
        openCountries();
    } else if (target == "previous") {
        move(-1);
    } else if (target == "next") {
        move(1);
    } else if (target == "play") {
        playPause();
    } else if (target == "stop") {
        stopPlayback();
    } else if (target == "mute") {
        toggleMute();
    }
}

void RadioUiController::key(const RadioInput& input) {
    std::string name = input.text;
    if (name.size() == 1) {
        name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    }
    if (input.ctrl) {
        const std::string action = cdpack::keyCommand("tuner", "ctrl", name);
        if (action == "quitter") {
            quit_ = true;
            if (hooks_.quit) {
                hooks_.quit();
            }
        } else if (action == "changer_source" && power_) {
            activate("usb");             // CD -> tuner -> USB -> CD
        }
        return;
    }
    if (!power_) {
        return;
    }
    if (decoderPopup_) {
        if (cdpack::keyCommand("tuner", "decodeur", name) == "fermer") {
            decoderPopup_ = false;
        }
        return;
    }
    if (searchOpen_) {
        const std::string action = cdpack::keyCommand("tuner", "recherche", name);
        if (action == "fermer") {
            closeSearch();
        } else if (action == "valider") {
            searchValidate();
        } else if (action == "effacer") {
            searchErase();
        } else if (action == "precedent") {
            searchStep(-1);
        } else if (action == "suivant") {
            searchStep(1);
        } else if (action == "espace") {
            searchType(' ');
        } else if (action == "saisie") {
            searchType(static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))));
        }
        return;
    }
    if (popup_.visible) {
        const std::string action = cdpack::keyCommand("tuner", "pays", name);
        if (action == "fermer") {
            closeCountries();
        } else if (action == "choisir") {
            chooseCountry(popup_.selected);
        } else if (action == "precedent") {
            moveCountry(-1);
        } else if (action == "suivant") {
            moveCountry(1);
        } else if (action == "lettre") {
            jumpToLetter(name[0]);
        }
        return;
    }
    const std::string action = cdpack::keyCommand("tuner", "principal", name);
    if (action == "lecture") {
        playPause();
    } else if (action == "arret") {
        stopPlayback();
    } else if (action == "precedent") {
        move(-1);
    } else if (action == "suivant") {
        move(1);
    } else if (action == "memoire") {
        if (input.shift) {
            store(name[0] - '1');
        } else {
            recall(name[0] - '1');
        }
    } else if (action == "pays") {
        openCountries();
    } else if (action == "recherche") {
        openSearch();
    } else if (action == "volume_plus") {
        changeVolume(2);
    } else if (action == "volume_moins") {
        changeVolume(-2);
    } else if (action == "muet") {
        toggleMute();
    }
}

// ------------------------------------------------------------------ lecture
void RadioUiController::select(const Station& station) {
    selected_ = station;
    if (logoUuid_ != station.uuid) {
        logoUuid_ = station.uuid;
        logo_.clear();
        backend_.requestLogo(station);
    }
    askThumbnails();
}

const std::vector<Station>& RadioUiController::browsing() const {
    return filterActive_ ? filtered_ : band_.stations;
}

void RadioUiController::move(int delta) {
    const std::vector<Station>& list = browsing();
    const int size = static_cast<int>(list.size());
    if (size == 0 || delta == 0) {
        return;
    }
    int index = -1;
    for (int i = 0; selected_ && i < size; ++i) {
        if (list[i].uuid == selected_->uuid) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        index = delta > 0 ? -1 : size;
    }
    index = ((index + delta) % size + size) % size;
    select(list[index]);
    splashUntil_ = kNever;
    resumeAfterSplash_ = false;
    // La connexion n'est ouverte qu'après le dernier mouvement ; à l'arrêt, la
    // station est seulement choisie
    tuneAt_ = wantPlay_ ? now_ + cdpack::delays().tuner.tune : kNever;
}

// Première station du genre suivant de la bande (façade Android) ; sans filtre de recherche
void RadioUiController::nextGenre() {
    if (filterActive_ || band_.empty() || band_.zones.empty()) {
        return;
    }
    const int index = selected_ ? band_.indexOf(selected_->uuid) : -1;
    int current = -1;
    for (size_t i = 0; i < band_.zones.size(); ++i) {
        const Zone& zone = band_.zones[i];
        if (index >= zone.first && index < zone.first + zone.count) {
            current = static_cast<int>(i);
        }
    }
    const size_t next = static_cast<size_t>(current + 1) % band_.zones.size();
    const int first = std::clamp(band_.zones[next].first, 0, band_.size() - 1);
    select(band_.stations[static_cast<size_t>(first)]);
    splashUntil_ = kNever;
    resumeAfterSplash_ = false;
    tuneAt_ = wantPlay_ ? now_ + cdpack::delays().tuner.tune : kNever;
}

void RadioUiController::stationSteps(int notches) {
    const int direction = notches > 0 ? 1 : -1;
    stationNotches_ = (stationNotches_ + notches) % (360 / cdpack::delays().tuner.notchDegrees);
    for (int i = 0; i < std::abs(notches); ++i) {
        notches_.push_back(now_);
        while (!notches_.empty() && now_ - notches_.front() > std::chrono::seconds(1)) {
            notches_.pop_front();
        }
        const int step =
            static_cast<int>(notches_.size()) >= cdpack::delays().tuner.fastNotches ? cdpack::delays().tuner.fastStep : 1;
        if (searchOpen_) {
            searchStep(direction * step);
        } else if (popup_.visible) {
            moveCountry(direction * step);
        } else {
            move(direction * step);
        }
    }
}

void RadioUiController::tune() {
    tuneAt_ = kNever;
    splashUntil_ = kNever;
    if (!selected_) {
        return;
    }
    wantPlay_ = true;
    if (tunedUuid_ != selected_->uuid) {
        tunedUuid_ = selected_->uuid;
        info_ = {};
    }
    streamTitle_.clear();
    state_ = StreamState::Connecting;
    saved_.lastStation = selected_;
    changed();
    backend_.play(*selected_);
}

void RadioUiController::playPause() {
    resumeAfterSplash_ = false;
    const bool failed = state_ == StreamState::Error || state_ == StreamState::NoDecoder;
    if (wantPlay_ && !failed && tuneAt_ == kNever) {
        wantPlay_ = false;
        state_ = StreamState::Paused;
        streamTitle_.clear();
        backend_.pause();
        return;
    }
    if (!selected_ && !band_.empty()) {
        select(band_.stations.front());
    }
    tune();
}

void RadioUiController::stopPlayback() {
    wantPlay_ = false;
    tuneAt_ = kNever;
    resumeAfterSplash_ = false;
    state_ = StreamState::Stopped;
    streamTitle_.clear();
    backend_.stop();
}

void RadioUiController::toggleMute() {
    saved_.muted = !saved_.muted;
    backend_.setMuted(saved_.muted);
    changed();
}

void RadioUiController::changeVolume(int delta) {
    if (delta == 0) {
        return;
    }
    saved_.volume = cdp::limitVolume(saved_.volume + delta);
    // Un changement de volume rétablit le son
    if (saved_.muted) {
        saved_.muted = false;
        backend_.setMuted(false);
    }
    systemVolume_.set(saved_.volume);
    backend_.setVolume(systemVolume_.gain(saved_.volume));
    volumeUntil_ = now_ + cdpack::delays().tuner.message;
    messageUntil_ = kNever;
    changed();
}

void RadioUiController::followSystemVolume() {
    int level = saved_.volume;
    if (!systemVolume_.follow(level)) {
        return;
    }
    backend_.setVolume(systemVolume_.gain(level));
    if (level == saved_.volume) {
        return;
    }
    saved_.volume = level;
    if (saved_.muted && level > 0) {
        saved_.muted = false;
        backend_.setMuted(false);
    }
    if (power_) {
        volumeUntil_ = now_ + cdpack::delays().tuner.message;
        messageUntil_ = kNever;
    }
    changed();
}

// ------------------------------------------------------------------ mémoires
void RadioUiController::recall(int preset) {
    if (!saved_.presets[preset]) {
        showMessage(cdpack::text("tuner.afficheur.memoire_vide", {{"n", std::to_string(preset + 1)}}));
        return;
    }
    select(*saved_.presets[preset]);
    resumeAfterSplash_ = false;
    tune();
}

void RadioUiController::store(int preset) {
    if (!selected_) {
        showMessage(cdpack::text("tuner.afficheur.aucune_station"));
        return;
    }
    saved_.presets[preset] = *selected_;
    // La mémoire garde le logo de la station en cours, déjà reçu s'il existe
    if (logoUuid_ == selected_->uuid && !logo_.empty()) {
        logos_[selected_->uuid] = std::make_shared<const std::string>(logo_);
    }
    askThumbnails();
    showMessage(cdpack::text("tuner.afficheur.preselection", {{"numero", std::to_string(preset + 1)}}) + kLeftArrow + upperText(selected_->name));
    recordUntil_ = now_ + cdpack::delays().tuner.recordLed;
    changed();
    flush();   // une mémoire n'attend pas
}

// ------------------------------------------------------------------ pays
void RadioUiController::fillCountries() {
    const std::string wanted =
        popupSelectionMoved_ && popup_.selected < static_cast<int>(popup_.items.size())
            ? popup_.items[popup_.selected].code
            : activeCountry();
    popup_.items.clear();
    for (const Country& country : orderCountries(countries_)) {
        popup_.items.push_back({country.code, country.name, country.stationCount,
                                country.code == settings_.preferredCountry});
    }
    popup_.loading = false;
    popup_.selected = 0;
    for (size_t i = 0; i < popup_.items.size(); ++i) {
        if (popup_.items[i].code == wanted) {
            popup_.selected = static_cast<int>(i);
        }
    }
}

void RadioUiController::openCountries() {
    popup_ = {};
    popup_.visible = true;
    popupSelectionMoved_ = false;
    if (countriesLoaded_) {
        fillCountries();
    } else {
        popup_.loading = true;
        backend_.requestCountries();
    }
}

void RadioUiController::closeCountries() {
    if (btMode_) {
        bluetooth_.cancel();
        syncBluetooth();
    }
    popup_.visible = false;
    popup_.genreMode = false;
}

bool RadioUiController::closePopups() {
    if (decoderPopup_) {
        decoderPopup_ = false;
        return true;
    }
    if (searchOpen_) {
        closeSearch();
        return true;
    }
    if (popup_.visible) {
        closeCountries();
        return true;
    }
    return false;
}

void RadioUiController::closeBluetooth() {
    bluetooth_.close();
    if (btMode_) {
        popup_ = {};
        btMode_ = false;
    }
}

void RadioUiController::openBluetooth() {
    if (!power_ || decoderPopup_) {
        return;
    }
    popup_ = {};
    btMode_ = false;
    if (!bluetooth_.open(now_)) {
        showMessage(cdpack::text("tuner.afficheur.bluetooth_indisponible"));
        return;
    }
    syncBluetooth();
}

void RadioUiController::syncBluetooth() {
    const cdpbt::PickerView& list = bluetooth_.view();
    if (!list.visible) {
        if (btMode_) {
            popup_ = {};
            btMode_ = false;
        }
        return;
    }
    btMode_ = true;
    popup_.visible = true;
    popup_.loading = list.loading;
    popup_.title = cdpack::text("tuner.fenetre.bluetooth.titre");
    popup_.items.clear();
    for (const std::string& name : list.names) {
        popup_.items.push_back({"", name, -1, false});
    }
    popup_.selected = list.selected;
}

// ------------------------------------------------------------------ genres
// Liste de sélection du bouton GENRE. Entrées : « Tous les genres » (retire le filtre), un genre
// par zone de la bande, puis « Annuler » ; la fenêtre se ferme après le choix
void RadioUiController::openGenres() {
    if (!power_ || decoderPopup_) {
        return;
    }
    closeBluetooth();
    closeSearch();
    popup_ = {};
    popup_.visible = true;
    popup_.genreMode = true;
    popup_.title = cdpack::text("tuner.fenetre.genre.titre");
    popupSelectionMoved_ = false;
    fillGenres();
}

void RadioUiController::fillGenres() {
    popup_.items.clear();
    popup_.items.push_back({"", cdpack::text("tuner.fenetre.genre.tous"), -1, false});
    int selected = 0;
    for (const Zone& zone : band_.zones) {
        if (zone.genre == genreFilter_ && !genreFilter_.empty()) {
            selected = static_cast<int>(popup_.items.size());
        }
        popup_.items.push_back({zone.genre, zone.genre, zone.count, false});
    }
    popup_.items.push_back({kGenreCancel, cdpack::text("tuner.fenetre.genre.annuler"), -1, false});
    // Bande pas encore reçue : seules les deux entrées fixes ; l'arrivée de la bande remplit la liste
    popup_.loading = band_.empty() && bandLoading_;
    popup_.selected = popupSelectionMoved_ ? std::clamp(popup_.selected, 0, static_cast<int>(popup_.items.size()) - 1)
                                           : selected;
}

void RadioUiController::chooseGenre(int index) {
    const std::string code = popup_.items[static_cast<size_t>(index)].code;
    closeCountries();
    if (code == kGenreCancel) {
        return;
    }
    if (code.empty()) {                  // « Tous les genres » : le filtre est retiré
        filterActive_ = false;
        filtered_.clear();
        filterText_.clear();
        genreFilter_.clear();
        changed();
        return;
    }
    for (const Zone& zone : band_.zones) {
        if (zone.genre != code || zone.count <= 0) {
            continue;
        }
        const int first = std::clamp(zone.first, 0, band_.size() - 1);
        const int last = std::clamp(zone.first + zone.count, first + 1, band_.size());
        filtered_.assign(band_.stations.begin() + first, band_.stations.begin() + last);
        filterActive_ = true;
        filterText_ = zone.genre;
        genreFilter_ = zone.genre;
        select(filtered_.front());
        splashUntil_ = kNever;
        resumeAfterSplash_ = false;
        tuneAt_ = wantPlay_ ? now_ + cdpack::delays().tuner.tune : kNever;
        changed();
        return;
    }
}

void RadioUiController::moveCountry(int lines) {
    if (btMode_) {
        bluetooth_.move(lines);
        syncBluetooth();
        return;
    }
    if (popup_.items.empty()) {
        return;
    }
    popup_.selected = std::clamp(popup_.selected + lines, 0,
                                 static_cast<int>(popup_.items.size()) - 1);
    popupSelectionMoved_ = true;
}

void RadioUiController::jumpToLetter(char letter) {
    if (btMode_) {
        return;
    }
    for (size_t i = 0; i < popup_.items.size(); ++i) {
        const std::string folded = foldForSort(popup_.items[i].name);
        // Les trois premiers pays sont hors de l'ordre alphabétique
        if (i >= 3 && !folded.empty() && folded[0] == letter) {
            popup_.selected = static_cast<int>(i);
            popupSelectionMoved_ = true;
            return;
        }
    }
}

// ------------------------------------------------------------------ recherche
void RadioUiController::openSearch() {
    if (!power_ || decoderPopup_) {
        return;
    }
    closeBluetooth();
    popup_.visible = false;
    searchOpen_ = true;
    searchPressed_.clear();
    // Une recherche en cours se poursuit : sa saisie est reprise
    searchText_ = filterActive_ ? filterText_ : std::string();
    if (fullListCountry_ != activeCountry()) {
        fullList_.clear();
        fullListLoading_ = true;
        backend_.requestFullList(activeCountry());
    }
    refreshMatches();
}

void RadioUiController::closeSearch() {
    searchOpen_ = false;
    searchPressed_.clear();
}

// Stations dont le nom commence par la saisie ; la première est montrée
void RadioUiController::refreshMatches() {
    matches_.clear();
    const std::string wanted = foldForSort(searchText_);
    for (const Station& station : fullList_) {
        if (searchKey(station.name).compare(0, wanted.size(), wanted) == 0) {
            matches_.push_back(station);
        }
    }
    searchSelected_ = 0;
}

void RadioUiController::searchType(char letter) {
    if (!std::isalnum(static_cast<unsigned char>(letter)) && letter != ' ') {
        return;
    }
    if (searchText_.size() >= kSearchLength || (letter == ' ' && searchText_.empty())) {
        return;
    }
    searchText_.push_back(letter);
    refreshMatches();
}

void RadioUiController::searchErase() {
    if (!searchText_.empty()) {
        searchText_.pop_back();
        refreshMatches();
    }
}

void RadioUiController::searchStep(int delta) {
    const int count = static_cast<int>(matches_.size());
    if (count > 0) {
        searchSelected_ = ((searchSelected_ + delta) % count + count) % count;
    }
}

// Entrée : le filtre devient la liste que parcourent ⏮ ⏭ et STATION, à partir de la station
// montrée, qui est jouée. Sans saisie, la recherche est abandonnée et la bande rétablie
void RadioUiController::searchValidate() {
    if (searchText_.empty()) {
        filterActive_ = false;
        filtered_.clear();
        filterText_.clear();
        closeSearch();
        return;
    }
    if (matches_.empty()) {
        return;   // la fenêtre indique « aucune radio » : la saisie reste à corriger
    }
    filterActive_ = true;
    genreFilter_.clear();
    filterText_ = searchText_;
    filtered_ = matches_;
    const Station station = matches_[searchSelected_];
    closeSearch();
    select(station);
    tune();
}

void RadioUiController::searchPress(const std::string& name) {
    if (name == "effacer") {
        searchErase();
    } else if (name == "annuler") {
        closeSearch();                   // ferme sans appliquer la recherche
    } else if (name == "entree") {
        searchValidate();
    } else if (name == "espace") {
        searchType(' ');
    } else if (name.size() == 1) {
        searchType(name[0]);
    }
}

void RadioUiController::chooseCountry(int index) {
    if (btMode_) {
        bluetooth_.choose(index, now_);
        syncBluetooth();
        return;
    }
    if (popup_.loading || index < 0 || index >= static_cast<int>(popup_.items.size())) {
        return;
    }
    if (popup_.genreMode) {
        chooseGenre(index);
        return;
    }
    const std::string code = popup_.items[index].code;
    closeCountries();
    if (code != activeCountry() || band_.empty()) {
        filterActive_ = false;
        filtered_.clear();
        genreFilter_.clear();
        saved_.activeCountry = code;
        band_ = {};
        loadBand();
        changed();
    }
}

// ------------------------------------------------------------------ vue
RadioView RadioUiController::view() const {
    RadioView v;
    v.power = power_;
    v.volume = saved_.volume;
    v.muted = saved_.muted;
    v.country = activeCountry();
    v.stationAngle = stationNotches_ * cdpack::delays().tuner.notchDegrees;
    v.vuLeftDb = needles_[0].db();
    v.vuRightDb = needles_[1].db();
    v.link = network_.type;

    for (const char* name : kCommands) {
        ButtonView button;
        button.pressed = pressed_ == name;
        // Seul Power répond appareil éteint, avec les boutons de choix d'appareil (§E1)
        const std::string id = name;
        button.enabled = power_ || id == "power" || id == "cd" || id == "usb" || id == "radio";
        button.on = power_;
        v.buttons[name] = button;
    }
    for (int i = 0; i < kPresets; ++i) {
        const std::string name = "preset" + std::to_string(i + 1);
        PresetView& preset = v.presets[i];
        const std::optional<Station>& stored = saved_.presets[i];
        preset.filled = stored.has_value();
        preset.genre = stored && !stored->genre.empty() ? stored->genre : kDash;
        preset.name = stored ? stored->name : std::string();
        preset.uuid = stored ? stored->uuid : std::string();
        if (stored) {
            const auto found = logos_.find(stored->uuid);
            if (found != logos_.end()) {
                preset.logo = found->second;
            }
        }
        preset.active =
            power_ && stored && selected_ && stored->uuid == selected_->uuid;
        if (pressed_ == name && !longPressDone_) {
            preset.longPress = std::clamp(
                std::chrono::duration<double>(now_ - pressedAt_).count() /
                    std::chrono::duration<double>(cdpack::delays().tuner.longPress).count(),
                0.0, 1.0);
        }
        v.buttons[name] = {pressed_ == name, preset.active, power_};
    }
    v.bandSize = band_.size();
    v.bandIndex = selected_ ? band_.indexOf(selected_->uuid) : -1;
    v.zones = band_.zones;
    v.dialPosition = dial_.position();
    const int shown = std::min(band_.size(), 6);
    for (int i = 0; i < shown; ++i) {
        const int at = shown > 1 ? (i * (band_.size() - 1) + (shown - 1) / 2) / (shown - 1) : 0;
        v.dialNames.push_back(band_.stations[static_cast<size_t>(at)].name);
    }
    if (!power_) {
        return v;   // en veille, les afficheurs sont éteints
    }

    v.state = state_;
    v.stateText = streamStateText(state_);
    v.splash = splashUntil_ != kNever;
    const int preset = selected_ ? saved_.presetOf(selected_->uuid) : -1;
    if (preset >= 0) {
        v.position = cdpack::text("tuner.afficheur.preselection", {{"numero", std::to_string(preset + 1)}});
    } else if (filterActive_ && selected_) {
        // Filtre validé : rang dans le résultat, précédé de la saisie
        int rank = -1;
        for (size_t i = 0; i < filtered_.size(); ++i) {
            if (filtered_[i].uuid == selected_->uuid) {
                rank = static_cast<int>(i);
            }
        }
        v.position = rank >= 0 ? filterText_ + " " + std::to_string(rank + 1) + "/" +
                                     std::to_string(filtered_.size())
                               : kDash;
    } else if (v.bandIndex >= 0) {
        v.position = std::to_string(v.bandIndex + 1) + "/" + std::to_string(v.bandSize);
    } else {
        v.position = kDash;
    }

    // Les données du flux ne valent que pour la station qu'il joue
    const bool tuned = selected_ && selected_->uuid == tunedUuid_ && tuneAt_ == kNever;
    if (v.splash) {
        v.station = cdpack::text("tuner.afficheur.titre_radio");
        v.title = cdpack::text("tuner.afficheur.pret");
    } else if (selected_) {
        v.station = selected_->name;
        v.genre = selected_->genre;
        v.stationUuid = selected_->uuid;
        v.stationTags = firstTags(*selected_);
        v.logo = logo_;
        const std::string title = tuned ? formatTitle(streamTitle_) : std::string();
        v.title = !title.empty() ? title : (!v.stationTags.empty() ? v.stationTags : kDash);
        const bool known = tuned && !info_.codec.empty();
        const std::string codec = known ? info_.codec : upperText(selected_->codec);
        const int bitrate = known && info_.bitrate > 0 ? info_.bitrate : selected_->bitrate;
        v.format = codec;
        if (bitrate > 0) {
            v.format += " " + std::to_string(bitrate) + " kbps";
        }
        v.hd = known && (info_.lossless || bitrate >= 256);
        v.stereo = tuned && info_.channels == 2;
        if (tuned && info_.sampleRate > 0) {
            v.details = frequency(info_.sampleRate) + kSeparator +
                        (info_.channels >= 2 ? cdpack::text("tuner.afficheur.stereo") : cdpack::text("tuner.afficheur.mono")) + kSeparator +
                        duration(snapshot_.listenSeconds);
        }
    } else {
        v.station = cdpack::text("tuner.afficheur.titre_radio");
        v.title = kDash;
    }

    if (now_ < messageUntil_) {
        v.message = message_;
    } else if (bandLoading_) {
        v.message = cdpack::text("tuner.afficheur.chargement");
    } else if (bandOffline_ && state_ == StreamState::Stopped) {
        v.message = cdpack::text("tuner.afficheur.hors_ligne");
    }
    if (now_ < volumeUntil_) {
        v.volumeMessage = cdpack::text("tuner.afficheur.volume", {{"valeur", std::to_string(saved_.volume)}});
    }

    const bool playing = state_ == StreamState::Live;
    v.bufferPercent = snapshot_.bufferPercent;
    v.quality = network_.online() || playing
                    ? receptionQuality(playing, snapshot_.bufferSeconds, snapshot_.rateRatio,
                                       snapshot_.underruns)
                    : 0.0;
    v.networkBars = networkBars(network_, v.quality);
    v.wifiLed = network_.online();
    const bool connecting =
        state_ == StreamState::Connecting || state_ == StreamState::Buffering;
    const auto halfPeriods =
        std::chrono::duration_cast<std::chrono::milliseconds>(now_.time_since_epoch()).count() /
        250;
    v.streamLed = playing || (connecting && halfPeriods % 2 == 0);
    v.recordLed = now_ < recordUntil_;
    v.buttons["play"].on = playing || connecting;
    v.buttons["mute"].on = saved_.muted;
    v.countries = popup_;
    v.filterText = filterActive_ ? filterText_ : std::string();
    v.filterSize = filterActive_ ? static_cast<int>(filtered_.size()) : 0;
    v.search.visible = searchOpen_;
    v.search.loading = fullListLoading_;
    v.search.text = searchText_;
    v.search.matchCount = static_cast<int>(matches_.size());
    v.search.selected = searchSelected_;
    v.search.stationName = matches_.empty() ? std::string() : matches_[searchSelected_].name;
    v.search.pressedKey = pressed_.rfind("cle:", 0) == 0 ? pressed_.substr(4) : std::string();
    v.bluetooth = bluetooth_.view().connected;
    v.decoder = {decoderPopup_, decoderLines_};
    v.spectrum = spectrum_;
    return v;
}

} // namespace webradio
