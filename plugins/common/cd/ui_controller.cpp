#include "plugins/common/ui_pack/delays.h"
#include "ui_controller.h"
#include "../text_utils.h"
#include "plugins/common/ui_pack/key_bindings.h"

#include <algorithm>
#include <cctype>

using json = nlohmann::json;

namespace cdpui {

namespace {
// Étapes d'apprentissage IR (IRLearningStage)
constexpr int kStartVolume = 50;
// Boutons de choix d'appareil : cliquables même appareil éteint
bool isSourceButton(const std::string& name) { return name == "cd" || name == "usb" || name == "tuner"; }

constexpr int kIrRequired = 0;
constexpr int kIrStep = 1;
constexpr int kIrCompleted = 2;
constexpr int kIrFailed = 3;
constexpr int kIrCancelled = 4;

constexpr const char* kIrDeviceAddress = "__ir_learning__";
constexpr int kIrCommandCount = 9;

template <typename Point>
bool isSet(const Point& point) {
    return point.time_since_epoch().count() != 0;
}
}

UiController::UiController(IPlayerEngine& engine, LayoutModel layout, UiHooks hooks, bool debugKeys)
    : engine_(engine), layout_(std::move(layout)), hooks_(std::move(hooks)), debugKeys_(debugKeys) {
    lcdTop_ = tr("cd.afficheur.pret_haut");
    lcdBottom_ = tr("cd.afficheur.pret_bas");
    for (const ButtonSpec& spec : layout_.buttons) {
        if (spec.disabled) {
            continue;
        }
        Button button;
        button.spec = spec;
        // Seul Power répond tant que l'appareil est éteint, avec les boutons de choix d'appareil
        // (CD, USB, TUNER), toujours cliquables (cahier §E1)
        button.enabled = spec.name == "power" || isSourceButton(spec.name);
        buttons_.push_back(button);
    }
    // Le curseur reprend le volume de l'appareil ; à défaut, il démarre à 50 % (cahier §0.4)
    systemVolume_ = cdp::VolumeLink(hooks_.systemVolume);
    const bool followed = systemVolume_.follow(volume_);
    const bool linked = systemVolume_.linked();
    const int forced = cdp::startVolume();
    engine_.setVolume(linked ? 100 : followed ? volume_
                                        : std::min(forced >= 0 ? forced : kStartVolume, cdp::volumeLimit()));
    if (!linked) {
        volume_ = std::clamp(engine_.volume(), 0, cdp::volumeLimit());
    }
    muted_ = engine_.isMuted();
}

void UiController::applyVolume(int volume) {
    volume_ = cdp::limitVolume(volume);
    systemVolume_.set(volume_);
    engine_.setVolume(systemVolume_.gain(volume_));
}

void UiController::followSystemVolume() {
    int level = volume_;
    if (!systemVolume_.follow(level)) {
        return;
    }
    engine_.setVolume(systemVolume_.gain(level));
    if (level == volume_) {
        return;
    }
    volume_ = level;
    if (muted_ && volume_ > 0) {
        muted_ = false;
        engine_.setMuted(false);
    }
    if (isPowerOn()) {
        showVolume();
    }
}

void UiController::showVolume() {
    showMessage(muted_ ? tr("cd.afficheur.muet") : tr("cd.afficheur.volume", {{"valeur", std::to_string(volume_)}}));
}

void UiController::changeVolume(int volume) {
    if (!isPowerOn()) {
        return;                              // le curseur ne répond pas en veille
    }
    applyVolume(volume);
    if (muted_ && volume_ > 0) {
        muted_ = false;                      // régler le volume lève le muet
        engine_.setMuted(false);
    }
    showVolume();
}

void UiController::toggleMute() {
    if (!isPowerOn()) {
        return;
    }
    muted_ = !muted_;
    engine_.setMuted(muted_);
    showVolume();
}

void UiController::enqueueEvent(const PlayerEvent& event) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    events_.push_back(event);
}

void UiController::enqueueInput(const UiInput& input) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    inputs_.push_back(input);
}

void UiController::tick(TimePoint now) {
    now_ = now;
    std::deque<PlayerEvent> events;
    std::deque<UiInput> inputs;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        events.swap(events_);
        inputs.swap(inputs_);
    }
    followSystemVolume();
    for (const UiInput& input : inputs) {
        handleInput(input);
    }
    for (const PlayerEvent& event : events) {
        handleEvent(event);
    }
    runTimers();
}

UiController::Button* UiController::findButton(const std::string& name) {
    for (Button& button : buttons_) {
        if (button.spec.name == name) {
            return &button;
        }
    }
    return nullptr;
}

const UiController::Button* UiController::findButton(const std::string& name) const {
    return const_cast<UiController*>(this)->findButton(name);
}

bool UiController::isPowerOn() const {
    const Button* power = findButton("power");
    return power && power->on;
}

bool UiController::hasCapability(unsigned capability) const {
    return (engine_.capabilities() & capability) != 0;
}

void UiController::send(char command) {
    if (command != '\0') {
        engine_.executeCommand(command);
    }
}

void UiController::showMessage(const std::string& text) {
    message_ = toLcdAscii(text);
    messageUntil_ = now_ + cdpack::delays().cd.message;
}

// ============================================================================
// Minuteries
// ============================================================================
void UiController::runTimers() {
    for (Button& button : buttons_) {
        if (isSet(button.autoOffAt) && now_ >= button.autoOffAt) {
            button.on = false;
            button.autoOffAt = TimePoint{};
        }
    }

    if (btListening_) {
        if (now_ >= btListenUntil_) {
            applyBluetoothStateAfterFailure();
            pin_ = PinPopup{};
        } else if (now_ >= btNextBlink_) {
            btNextBlink_ = now_ + cdpack::delays().cd.btBlink;
            btBlinkOn_ = !btBlinkOn_;
            setBluetoothButton(btBlinkOn_);
        }
    }

    if (bt_.visible && bt_.loading && now_ - bt_.loadingSince >= cdpack::delays().cd.btPopupTimeout) {
        bt_ = BtPopup{};
        if (btListening_) {
            applyBluetoothStateAfterFailure();
        }
    }

    if (isSet(detectDiscAt_) && now_ >= detectDiscAt_) {
        detectDiscAt_ = TimePoint{};
        send('d');
    }
    if (isSet(powerOffUntil_) && now_ >= powerOffUntil_) {
        powerOffUntil_ = TimePoint{};
    }
    if (isSet(messageUntil_) && now_ >= messageUntil_) {
        messageUntil_ = TimePoint{};
        message_.clear();
    }
}

// ============================================================================
// Entrées
// ============================================================================
void UiController::handleInput(const UiInput& input) {
    switch (input.type) {
        case UiInput::Type::PointerDown:
            handlePointerDown(input.text);
            break;
        case UiInput::Type::PointerUp:
            handlePointerUp(input.text);
            break;
        case UiInput::Type::PointerCancel:
            for (Button& button : buttons_) {
                button.pressed = false;
            }
            pressedButton_.clear();
            break;
        case UiInput::Type::ChooseBluetooth:
        if (isPowerOn() && hasCapability(IPlayerEngine::CAP_BLUETOOTH)) {
            triggerBluetoothOutputSelection();
        }
        break;
    case UiInput::Type::PairRemote:
        if (isPowerOn() && hasCapability(IPlayerEngine::CAP_BLUETOOTH)) {
            triggerBluetoothInputSelection();
        }
        break;
    case UiInput::Type::LearnIr:
        if (isPowerOn() && engine_.irSensorPresent()) {
            engine_.startIrLearning();
        }
        break;
    case UiInput::Type::BtSelect:
            // Garde contre le relâchement qui a ouvert la popup
            if (bt_.visible && !bt_.loading && now_ - bt_.listShownAt >= cdpack::delays().cd.btListGuard) {
                handleBtSelect(input.index);
            }
            break;
        case UiInput::Type::BtScroll:
            if (bt_.visible && !bt_.loading && !bt_.items.empty()) {
                const int last = static_cast<int>(bt_.items.size()) - 1;
                bt_.selected = std::clamp(bt_.selected + input.index, 0, last);
            }
            break;
        case UiInput::Type::PinKey:
            handlePinKey(input.text);
            break;
        case UiInput::Type::IrValidate:
            if (ir_.visible && ir_.decision) {
                engine_.commitIrLearning();
                ir_ = IrPopup{};
            }
            break;
        case UiInput::Type::IrCancel:
            if (ir_.visible) {
                engine_.cancelIrLearning();
                ir_ = IrPopup{};
            }
            break;
        case UiInput::Type::Key:
            handleKey(input.text, input.ctrl);
            break;
        case UiInput::Type::Volume:
            changeVolume(input.index);
            break;
        case UiInput::Type::VolumeStep:
            changeVolume(volume_ + input.index);
            break;
    }
}

void UiController::handlePointerDown(const std::string& target) {
    // Pendant le compte à rebours, toucher n'importe quel élément rallume
    if (isSet(powerOffUntil_) && target != "power" &&
        std::find(layout_.widgetNames.begin(), layout_.widgetNames.end(), target) !=
            layout_.widgetNames.end()) {
        if (Button* power = findButton("power")) {
            power->on = true;
        }
        enableControls();
    }

    Button* button = findButton(target);
    if (!button || !button->enabled) {
        return;
    }
    if (button->spec.name == "bluetooth" && !hasCapability(IPlayerEngine::CAP_BLUETOOTH)) {
        showMessage(tr("cd.afficheur.bluetooth_indisponible"));
        return;
    }
    if (!button->pressed) {
        button->pressed = true;
        button->pressStart = now_;
    }
    pressedButton_ = target;
    // Le bouton Bluetooth n'agit qu'au relâchement
    if (button->spec.name != "bluetooth") {
        send(button->spec.keyEvent);
    }
}

void UiController::handlePointerUp(const std::string&) {
    // Le relâchement concerne le bouton appuyé, où que soit le pointeur
    Button* button = findButton(pressedButton_);
    pressedButton_.clear();
    if (!button || !button->pressed) {
        return;
    }
    button->pressed = false;
    // Maintenu trop longtemps : pas d'impulsion
    if (now_ - button->pressStart < cdpack::delays().cd.longPress) {
        toggleButton(*button);
    }
    if (button->spec.name == "bluetooth") {
        bluetoothButtonReleased();
    }
}

void UiController::switchOn() {
    Button* power = findButton("power");
    if (power && !power->on) {
        power->on = true;
        applyPowerState(true, true);
    }
}

void UiController::switchOff() {
    Button* power = findButton("power");
    if (!power || !power->on) {
        return;
    }
    power->on = false;
    paused_ = false;
    applyPowerState(false, false);
    powerOffUntil_ = TimePoint{};
    bt_ = BtPopup{};
    pin_ = PinPopup{};
    ir_ = IrPopup{};
    engine_.releaseAudio();
}

void UiController::toggleButton(Button& button) {
    if (button.spec.name == "mute") {
        toggleMute();                        // l'état vient du moteur, pas de bascule locale
        return;
    }
    if (button.spec.momentary) {
        // La bascule revient à l'hôte, pas au moteur : le bouton ne reste pas
        // allumé
        if (isSourceButton(button.spec.name) || button.spec.name == "eq") {
            // Les boutons de choix d'appareil agissent aussi appareil éteint : l'hôte affiche
            // l'appareil choisi et le met sous tension sans lecture. « eq » : fenêtre de
            // l'égaliseur, tenue par l'hôte, réservée à l'appareil allumé
            if (hooks_.switchSource && (isPowerOn() || button.spec.name != "eq")) {
                hooks_.switchSource(button.spec.name == "tuner" ? "radio"
                                    : button.spec.name == "eq"  ? "eq"
                                    : button.spec.name == "cd"  ? "cd" : "usb");
            }
            return;
        }
        button.on = true;
        button.autoOffAt = now_ + cdpack::delays().cd.momentaryPulse;
        return;
    }
    // Play suit uniquement le moteur : la commande part à l'appui, sa réponse
    // précède souvent le relâchement et une bascule locale l'annulerait (D19)
    if (button.spec.name == "play") {
        return;
    }
    button.on = !button.on;
    if (button.spec.name == "power") {
        applyPowerState(button.on, button.on);
    }
}

void UiController::applyPowerState(bool on, bool detectDisc) {
    if (!on) {
        for (Button& button : buttons_) {
            if (button.spec.name != "power") {
                button.enabled = isSourceButton(button.spec.name);
                button.on = false;
                button.pressed = false;
                button.autoOffAt = TimePoint{};
            }
        }
        detectDiscAt_ = TimePoint{};
        paused_ = false;
        powerOffUntil_ = now_ + cdpack::delays().cd.powerOffCountdown;
        engine_.enterStandby();
        return;
    }
    enableControls();
    if (detectDisc) {
        // Rien du disque précédent avant la nouvelle lecture
        forgetDisc();
        lcdTop_ = tr("cd.afficheur.pret_haut");
        lcdBottom_ = tr("cd.afficheur.pret_bas");
        detectDiscAt_ = now_ + detectDelay_;
    }
}

void UiController::forgetDisc() {
    lookupStatus_ = PlayerEvent::LOOKUP_NONE;
    trackCount_ = 0;
    currentTrack_ = 0;
    trackDurations_.clear();
    positionSeconds_ = 0;
    trackTitles_.clear();
    artist_.clear();
    album_.clear();
    releaseId_.clear();
    requestedCover_.clear();
    if (hooks_.clearCover) {
        hooks_.clearCover();
    }
}

void UiController::enableControls() {
    for (Button& button : buttons_) {
        button.enabled = true;
    }
    powerOffUntil_ = TimePoint{};
}

void UiController::handleKey(const std::string& key, bool ctrl) {
    std::string lower = key;
    if (lower.size() == 1) {
        lower[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(lower[0])));
    }
    if (ctrl) {
        const std::string action = cdpack::keyCommand("cd", "ctrl", lower);
        if (action == "quitter") {
            quit_ = true;
        } else if (action == "changer_source" && isPowerOn() && hooks_.switchSource) {
            hooks_.switchSource("radio");        // CD -> tuner -> USB -> CD
        }
        return;
    }

    if (debugKeys_) {
        const std::string action = cdpack::keyCommand("cd", "debug", lower);
        if (action == "masquer_lcd") {
            debugLcdHidden_ = !debugLcdHidden_;
            return;
        }
        if (action == "popup_bluetooth") {
            if (bt_.visible) {
                bt_ = BtPopup{};
            } else {
                bt_ = BtPopup{};
                bt_.visible = true;
                bt_.loading = true;
                bt_.loadingSince = now_;
            }
            return;
        }
        if (action == "apprentissage_ir") {
            engine_.startIrLearning();
            return;
        }
    }

    char command = '\0';
    const std::string action = cdpack::keyCommand("cd", "principal", lower);
    if (action == "lecture") {
        command = 'p';
    } else if (action == "suivant") {
        command = 'n';
    } else if (action == "precedent") {
        command = 'b';
    } else if (action == "arret") {
        command = 's';
    } else if (action == "ejecter") {
        command = 'e';
    } else if (action == "volume_plus") {
        changeVolume(volume_ + 5);
    } else if (action == "volume_moins") {
        changeVolume(volume_ - 5);
    } else if (action == "muet") {
        toggleMute();
    }
    if (command != '\0') {
        send(command);
        handleRemoteCommand(command);   // même retour visuel qu'une télécommande
    }
}

// Retour visuel d'une commande venue d'ailleurs que des boutons
void UiController::handleRemoteCommand(char command) {
    if (command == 'w') {
        if (Button* power = findButton("power")) {
            toggleButton(*power);
        }
        return;
    }
    for (Button& button : buttons_) {
        if (button.enabled && button.spec.keyEvent == command) {
            toggleButton(button);
            return;
        }
    }
}

// ============================================================================
// Bluetooth
// ============================================================================
void UiController::setBluetoothButton(bool on) {
    if (Button* button = findButton("bluetooth")) {
        button->on = on;
    }
}

void UiController::bluetoothButtonReleased() {
    Button* button = findButton("bluetooth");
    if (!button) {
        return;
    }
    // Second clic pendant l'écoute : arrêt
    if (btListening_) {
        stopBluetoothListening();
        pin_ = PinPopup{};
        button->on = false;
        return;
    }
    const bool toggledOn = button->on;
    button->on = false;
    if (toggledOn) {
        triggerBluetoothOutputSelection();
    }
}

void UiController::triggerBluetoothOutputSelection() {
    stopBluetoothListening();
    pin_ = PinPopup{};
    bt_ = BtPopup{};
    bt_.visible = true;
    bt_.loading = true;
    bt_.loadingSince = now_;
    send(layout_.bluetooth.scanOutput);
    setBluetoothButton(false);
}

void UiController::triggerBluetoothInputSelection() {
    startBluetoothListening();
    bt_ = BtPopup{};
    pin_ = PinPopup{};
    pin_.visible = true;
    send(layout_.bluetooth.scanInput);
    setBluetoothButton(false);
}

void UiController::startBluetoothListening() {
    btListening_ = true;
    btBlinkOn_ = true;
    btNextBlink_ = now_ + cdpack::delays().cd.btBlink;
    btListenUntil_ = now_ + cdpack::delays().cd.btListenWindow;
    setBluetoothButton(true);
}

void UiController::stopBluetoothListening() {
    btListening_ = false;
    btListenUntil_ = TimePoint{};
}

void UiController::applyBluetoothStateAfterFailure() {
    stopBluetoothListening();
    setBluetoothButton(btAnyConnected_ || btPreferredConnected_);
}

void UiController::closeBluetoothPopups() {
    bt_ = BtPopup{};
    pin_ = PinPopup{};
}

void UiController::bluetoothConnectionFailed() {
    closeBluetoothPopups();
    if (btListening_) {
        applyBluetoothStateAfterFailure();
    } else {
        setBluetoothButton(false);
    }
}

void UiController::showDeviceList(const std::vector<BluetoothDeviceInfo>& devices) {
    const std::string preferred =
        hooks_.preferredBluetoothAddress ? hooks_.preferredBluetoothAddress() : std::string();
    bt_.items = devices;
    if (btListening_) {
        // En écoute d'entrée, l'apprentissage IR est proposé en alternative
        bt_.items.push_back({tr("cd.fenetre.bluetooth.nouvelle_telecommande"), kIrDeviceAddress, false, false});
    }
    bt_.items.push_back({tr("cd.fenetre.bluetooth.annuler"), "", false, false});
    bt_.selected = 0;
    if (!preferred.empty()) {
        for (size_t i = 0; i < bt_.items.size(); ++i) {
            if (bt_.items[i].address == preferred || bt_.items[i].name == preferred) {
                bt_.selected = static_cast<int>(i);
                break;
            }
        }
    }
    bt_.loading = false;
    bt_.visible = true;
    bt_.listShownAt = now_;
    pin_ = PinPopup{};
}

void UiController::handleBtSelect(int index) {
    const int count = static_cast<int>(bt_.items.size());
    if (index < 0 || index >= count) {
        return;
    }
    bt_.selected = index;

    if (index == count - 1) {   // Annuler
        bt_ = BtPopup{};
        setBluetoothButton(false);
        send(layout_.bluetooth.cancelSelection);
        return;
    }

    // L'entrée IR n'existe pas côté moteur
    if (bt_.items[static_cast<size_t>(index)].address == kIrDeviceAddress) {
        bt_ = BtPopup{};
        applyBluetoothStateAfterFailure();
        engine_.startIrLearning();
        return;
    }

    if (index >= layout_.bluetooth.maxSelectable) {
        bt_ = BtPopup{};
        setBluetoothButton(false);
        return;
    }
    setBluetoothButton(true);
    engine_.selectBluetoothDevice(index);
    bt_ = BtPopup{};
    bt_.visible = true;
    bt_.loading = true;
    bt_.loadingSince = now_;
}

void UiController::handlePinKey(const std::string& key) {
    if (!pin_.visible) {
        return;
    }
    if (key == "EFF") {
        if (!pin_.digits.empty()) {
            pin_.digits.pop_back();
        }
    } else if (key == "OK") {
        if (pin_.digits.size() != 6) {
            return;
        }
        if (!hooks_.savePin || !hooks_.savePin(pin_.digits)) {
            if (hooks_.log) {
                hooks_.log(cdpack::journalText("journal.cd.pin_non_enregistre"));
            }
            return;
        }
        send(layout_.bluetooth.inputPinSubmit);
        pin_ = PinPopup{};
    } else if (key.size() == 1 && std::isdigit(static_cast<unsigned char>(key[0])) &&
               pin_.digits.size() < 6) {
        pin_.digits += key;
    }
}

// ============================================================================
// Événements du moteur
// ============================================================================
void UiController::handleEvent(const PlayerEvent& event) {
    switch (event.type) {
        case PlayerEvent::VOLUME_CHANGED:
            // Liée au système, la télécommande n'indique que le pas à lui appliquer
            if (!systemVolume_.linked()) {
                volume_ = cdp::limitVolume(event.intValue);
                systemVolume_.set(volume_);      // télécommande : niveau mémorisé
                if (volume_ != event.intValue) {
                    engine_.setVolume(systemVolume_.gain(volume_));
                }
            } else if (event.volumeStep != 0) {
                applyVolume(volume_ + event.volumeStep);
            } else {
                engine_.setVolume(100);
            }
            muted_ = event.boolValue;
            if (isPowerOn()) {
                showVolume();
            }
            break;

        case PlayerEvent::TRACK_CHANGED:
            if (event.trackCount > 0) {
                trackCount_ = event.trackCount;
            }
            currentTrack_ = event.intValue;
            lcdShowPlayback(currentTrack_, event.currentTime);
            break;

        case PlayerEvent::PLAY_STATE_CHANGED:
            if (Button* play = findButton("play")) {
                play->on = event.boolValue;
            }
            // Pause : le moteur garde la piste courante (intValue > 0) ; l'arrêt la remet à 0.
            // Lecture/Pause clignote en pause et reste éteint à l'arrêt (cahier §0.1)
            paused_ = !event.boolValue && event.intValue > 0;
            if (event.trackCount > 0) {
                trackCount_ = event.trackCount;
            }
            // Le moteur fait foi : après un arrêt, il est revenu à la piste 1
            if (event.intValue > 0) {
                currentTrack_ = event.intValue;
            }
            if (event.boolValue) {
                lcdShowPlayback(currentTrack_, event.currentTime);
            } else {
                lcdShowDisc();
            }
            break;

        case PlayerEvent::CD_INSERTED:
            if (event.trackCount > 0) {
                trackCount_ = event.trackCount;
            }
            trackDurations_ = event.trackDurations;
            currentTrack_ = 1;
            // Métadonnées d'un disque précédent
            artist_ = event.artist;
            album_ = event.album;
            releaseId_ = event.releaseId;
            trackTitles_ = event.trackTitles;
            lookupStatus_ = PlayerEvent::LOOKUP_NONE;
            if (!releaseId_.empty()) {
                requestCover();
            }
            lcdShowDisc();
            break;

        case PlayerEvent::CD_METADATA:
            artist_ = event.artist;
            album_ = event.album;
            releaseId_ = event.releaseId;
            trackTitles_ = event.trackTitles;
            lookupStatus_ = PlayerEvent::LOOKUP_NONE;
            requestCover();
            lcdShowDisc();
            break;

        case PlayerEvent::CD_LOOKUP_STATUS: {
            lookupStatus_ = event.intValue;
            // Disque non ouvert : ni pistes ni fiche, seulement la cause
            if (lookupStatus_ == PlayerEvent::LOOKUP_DRIVE_DENIED ||
                lookupStatus_ == PlayerEvent::LOOKUP_DRIVE_REMOTE) {
                lcdTop_ = tr("cd.afficheur.acces_refuse");
                lcdBottom_ = lookupStatus_ == PlayerEvent::LOOKUP_DRIVE_REMOTE
                                 ? tr("cd.afficheur.session_distante")
                                 : tr("cd.afficheur.refuse_systeme");
                break;
            }
            if (lookupStatus_ == PlayerEvent::LOOKUP_DRIVE_UNREADABLE) {
                lcdTop_ = tr("cd.afficheur.cd_illisible");
                lcdBottom_ = tr("cd.afficheur.verifier_disque");
                break;
            }
            // En lecture, l'écran garde la piste : l'état paraîtra à l'arrêt
            const Button* play = findButton("play");
            if (trackCount_ > 0 && !(play && play->on)) {
                lcdShowDisc();
            }
            break;
        }

        case PlayerEvent::CD_EJECTED:
            paused_ = false;
            forgetDisc();
            lcdTop_ = tr("cd.afficheur.aucun_disque");
            lcdBottom_.clear();
            break;

        case PlayerEvent::BLUETOOTH_DEVICE_LIST:
            if (bt_.visible) {
                showDeviceList(event.bluetoothDevices);
            }
            break;

        case PlayerEvent::BLUETOOTH_CONNECTED: {
            closeBluetoothPopups();
            const std::string preferred =
                hooks_.preferredBluetoothAddress ? hooks_.preferredBluetoothAddress() : std::string();
            if (!preferred.empty() && event.stringValue == preferred) {
                btPreferredConnected_ = true;
            }
            stopBluetoothListening();
            btAnyConnected_ = true;
            setBluetoothButton(true);
            break;
        }

        case PlayerEvent::BLUETOOTH_DISCONNECTED:
            closeBluetoothPopups();
            btAnyConnected_ = false;
            if (btListening_) {
                applyBluetoothStateAfterFailure();
            } else {
                setBluetoothButton(false);
            }
            break;

        case PlayerEvent::PLAYER_ERROR:
            if (event.errorDomain == 1) {
                bluetoothConnectionFailed();
            }
            if (!event.stringValue.empty() && event.errorDomain != 1) {
                showMessage(event.stringValue);
            } else if (event.errorDomain == 1) {
                showMessage(tr("cd.afficheur.echec_bluetooth"));
            }
            break;

        case PlayerEvent::REMOTE_COMMAND:
            handleRemoteCommand(event.commandChar);
            break;

        case PlayerEvent::IR_LEARNING:
            handleIrEvent(event);
            break;
    }
}

void UiController::handleIrEvent(const PlayerEvent& event) {
    switch (event.irLearningStage) {
        case kIrRequired:
        case kIrStep:
            if (!ir_.visible) {
                ir_ = IrPopup{};
                ir_.visible = true;
            }
            ir_.decision = false;
            ir_.button = event.irButtonName;
            ir_.step = std::max(0, event.irStepIndex);
            ir_.total = std::max(event.irTotalSteps, kIrCommandCount);
            ir_.status = tr("cd.fenetre.ir.detectee");
            if (event.irLearningStage == kIrRequired) {
                ir_.status = tr("cd.fenetre.ir.appuyer");
            }
            break;
        case kIrCompleted:
            ir_.visible = true;
            ir_.decision = true;
            ir_.total = std::max(ir_.total, kIrCommandCount);
            ir_.step = ir_.total;
            ir_.status = tr("cd.fenetre.ir.terminee");
            break;
        case kIrFailed:
            ir_ = IrPopup{};
            if (!hasCapability(IPlayerEngine::CAP_IR)) {
                showMessage(tr("cd.afficheur.ir_indisponible"));
            }
            break;
        case kIrCancelled:
        default:
            ir_ = IrPopup{};
            break;
    }
}

// ============================================================================
// LCD et pochette
// ============================================================================
void UiController::lcdShowDisc() {
    int total = 0;
    for (int duration : trackDurations_) {
        total += duration;
    }
    lcdTop_ = tr("cd.afficheur.pistes_duree", {{"n", std::to_string(trackCount_)}, {"duree", formatDuration(total)}});
    if (artist_.empty() && album_.empty()) {
        switch (lookupStatus_) {
            case PlayerEvent::LOOKUP_SEARCHING: lcdBottom_ = tr("cd.afficheur.recherche"); return;
            case PlayerEvent::LOOKUP_UNREACHABLE: lcdBottom_ = tr("cd.afficheur.serveur_lent"); return;
            case PlayerEvent::LOOKUP_UNKNOWN_DISC: lcdBottom_ = tr("cd.afficheur.disque_inconnu"); return;
            case PlayerEvent::LOOKUP_REJECTED: lcdBottom_ = tr("cd.afficheur.recherche_refusee"); return;
            default: break;
        }
    }
    lcdBottom_ = (artist_.empty() ? tr("cd.afficheur.artiste_inconnu") : artist_) + " - " +
                 (album_.empty() ? tr("cd.afficheur.album_inconnu") : album_);
}

void UiController::lcdShowPlayback(int track, int seconds) {
    positionSeconds_ = seconds;
    const size_t index = static_cast<size_t>(track - 1);
    const int duration = (track >= 1 && index < trackDurations_.size()) ? trackDurations_[index] : 0;
    lcdTop_ = std::to_string(track) + "/" + std::to_string(trackCount_) + " - " +
              formatDuration(seconds) + "/" + formatDuration(duration);
    const std::string title = (track >= 1 && index < trackTitles_.size())
                                  ? trackTitles_[index]
                                  : tr("cd.afficheur.piste", {{"n", std::to_string(track)}});
    lcdBottom_ = (artist_.empty() ? tr("cd.afficheur.artiste_inconnu") : artist_) + " - " + title;
}

void UiController::requestCover() {
    // CD_INSERTED puis CD_METADATA portent le même disque
    const std::string key = releaseId_ + '|' + artist_ + '|' + album_;
    if (hooks_.requestCover && key != requestedCover_) {
        requestedCover_ = key;
        hooks_.requestCover(releaseId_, artist_, album_);
    }
}

// ============================================================================
// Modèle de vue
// ============================================================================
CdDisc UiController::disc() const {
    CdDisc d;
    if (!isPowerOn() || trackCount_ == 0) {
        return d;
    }
    d.artist = artist_;
    d.album = album_;
    d.titles = trackTitles_;
    d.durations = trackDurations_;
    d.trackCount = trackCount_;
    d.currentTrack = currentTrack_;
    const Button* play = findButton("play");
    d.playing = play && play->on;
    d.paused = paused_;
    d.seconds = d.playing || d.paused ? positionSeconds_ : 0;
    return d;
}

json UiController::viewModel() const {
    const bool power = isPowerOn();
    const bool popupVisible = bt_.visible || pin_.visible || ir_.visible;

    json buttons = json::object();
    for (const Button& button : buttons_) {
        buttons[button.spec.name] = {
            // Sélecteur de source : seul le bouton de l'appareil affiché (CD) est allumé (§0.3)
            {"on", button.spec.name == "mute" ? (muted_ && power)
                   : button.spec.name == "cd" ? power : button.on},
            {"enabled", button.enabled},
            // Lecture/Pause clignote en pause (le rythme est donné par la façade)
            {"blinking", (button.spec.name == "bluetooth" && btListening_) ||
                         (button.spec.name == "play" && power && paused_ && !button.on)}};
    }

    json items = json::array();
    for (const BluetoothDeviceInfo& item : bt_.items) {
        items.push_back({{"label", toLcdAscii(item.name.empty() ? item.address : item.name)},
                         {"connected", item.connected}});
    }

    std::string question = tr("cd.fenetre.ir.question");
    std::string command = tr("cd.fenetre.ir.commande_inconnue");
    if (ir_.decision) {
        question = tr("cd.fenetre.ir.confirmer");
        command = tr("cd.fenetre.ir.apprentissage_termine");
    } else if (!ir_.button.empty()) {
        question = tr("cd.fenetre.ir.appuyer_sur", {{"touche", toLcdAscii(ir_.button)}});
        command = tr("cd.fenetre.ir.commande", {{"touche", toLcdAscii(ir_.button)}});
    } else if (ir_.visible) {
        command = tr("cd.fenetre.ir.commande",
                     {{"touche", tr("cd.fenetre.ir.touche." + std::to_string(std::clamp(ir_.step, 0, kIrCommandCount - 1) + 1))}});
    }
    const int total = std::max(1, ir_.total);
    const std::string progress = tr("cd.fenetre.ir.etape", {{"n", std::to_string(std::clamp(ir_.step, 0, total))},
                                                              {"total", std::to_string(total)}});

    const int countdown =
        isSet(powerOffUntil_)
            ? static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   powerOffUntil_ - now_).count())
            : 0;

    return {
        {"power", power},
        // arrondi à la seconde : évite une mise à jour à chaque image
        {"powerOffCountdownMs", countdown > 0 ? ((countdown + 999) / 1000) * 1000 : 0},
        {"buttons", buttons},
        {"volume", {{"value", volume_}, {"muted", muted_}, {"enabled", power}}},
        {"lcd",
         {{"top", toLcdAscii(lcdTop_)},
          {"bottom", message_.empty() ? toLcdAscii(lcdBottom_) : message_},
          {"message", !message_.empty()},
          {"enabled", power || !message_.empty()},
          {"hidden", popupVisible || debugLcdHidden_}}},
        {"eq",
         {{"enabled", power},
          {"columns", layout_.equalizerColumns},
          {"rows", layout_.equalizerRows}}},
        {"cover", {{"visible", power}}},
        {"popups",
         {{"bt",
           {{"visible", bt_.visible},
            {"mode", bt_.loading ? "loading" : "list"},
            {"items", items},
            {"selected", bt_.selected},
            {"lines", layout_.popupLines}}},
          {"pin", {{"visible", pin_.visible}, {"digits", pin_.digits}}},
          {"ir",
           {{"visible", ir_.visible},
            {"decision", ir_.decision},
            {"question", question},
            {"progress", progress},
            {"command", command},
            {"status", ir_.decision ? tr("cd.fenetre.ir.choisir")
                                    : tr("cd.fenetre.ir.commande_demandee")}}}}},
        {"caps",
         {{"bluetooth", hasCapability(IPlayerEngine::CAP_BLUETOOTH)},
          {"ir", hasCapability(IPlayerEngine::CAP_IR)}}},
    };
}

} // namespace cdpui
