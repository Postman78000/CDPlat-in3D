#include "wifi_window.h"

#include "plugins/common/ui_pack/messages.h"

#include <algorithm>
#include <cctype>

namespace cdpstyle {
namespace {

using cdp::wifi::Security;

constexpr auto kScanTime = std::chrono::seconds(3);
constexpr auto kScanLimit = std::chrono::seconds(10);
constexpr auto kConnectLimit = std::chrono::seconds(20);
constexpr auto kPoll = std::chrono::seconds(1);

std::string bars(int signal) {
    return std::to_string(std::clamp(2 * (signal + 100), 0, 100)) + " %";
}

} // namespace

void WifiWindow::open(Clock::time_point now) {
    message_.clear();
    scan(now);
}

void WifiWindow::close() {
    // Fermée pendant l'essai : l'ancien réglage revient
    if (step_ == Step::Connecting) {
        cdp::wifi::restore(previous_);
    }
    step_ = Step::Closed;
    key_.clear();
}

void WifiWindow::scan(Clock::time_point now) {
    cdp::wifi::startScan();
    step_ = Step::Scanning;
    since_ = polled_ = now;
    selected_ = 0;
}

void WifiWindow::tick(Clock::time_point now) {
    if (step_ == Step::Scanning && now - since_ >= kScanTime && now - polled_ >= kPoll) {
        polled_ = now;
        networks_ = cdp::wifi::scanResults();
        status_ = cdp::wifi::status();
        if (!networks_.empty() || now - since_ >= kScanLimit) {
            step_ = Step::List;
        }
    } else if (step_ == Step::Connecting && now - polled_ >= kPoll) {
        polled_ = now;
        status_ = cdp::wifi::status();
        if (status_.connected && status_.ssid == chosen_.ssid) {
            message_ = cdpack::text("wifi.connecte", {{"nom", chosen_.ssid}});
            step_ = Step::List;
            key_.clear();
        } else if (now - since_ >= kConnectLimit) {
            cdp::wifi::restore(previous_);
            message_ = cdpack::text("wifi.echec");
            // La clé reste saisie, pour la corriger
            step_ = chosen_.security == Security::Open ? Step::List : Step::Key;
        }
    }
}

Window WifiWindow::window() const {
    Window w;
    if (step_ == Step::Closed) {
        return w;
    }
    if (step_ == Step::Key) {
        w.kind = WindowKind::TextInput;
        w.title = chosen_.ssid;
        // La saisie ne prend que de l'ASCII : un point par caractère
        for (size_t i = 0; !shown_ && i < key_.size(); ++i) {
            w.input += "\u2022";
        }
        if (shown_) {
            w.input = key_;
        }
        w.eye = shown_ ? 2 : 1;
        w.confirm = true;
        w.page = page_;
        w.lines = {message_.empty() ? cdpack::text("wifi.cle") : message_};
        return w;
    }
    w.kind = WindowKind::List;
    w.title = step_ == Step::Connecting ? cdpack::text("wifi.connexion", {{"nom", chosen_.ssid}})
              : !message_.empty()       ? message_
                                        : cdpack::text("wifi.titre");
    w.loading = step_ != Step::List;
    w.selected = selected_;
    if (step_ == Step::List) {
        w.items.push_back({"", cdpack::text("wifi.rechercher"), "", false, true});
        for (const cdp::wifi::Network& network : networks_) {
            std::string name = network.ssid;
            if (network.security == Security::Unsupported) {
                name = cdpack::text("wifi.non_pris", {{"nom", name}});
            } else if (network.security == Security::Open) {
                name = cdpack::text("wifi.ouvert", {{"nom", name}});
            }
            const bool current = status_.connected && status_.ssid == network.ssid;
            w.items.push_back({"", name, bars(network.signal), current, true});
        }
    }
    return w;
}

void WifiWindow::choose(int row, Clock::time_point now) {
    message_.clear();
    if (row == 0) {
        scan(now);
        return;
    }
    if (row < 0 || row > static_cast<int>(networks_.size())) {
        return;
    }
    chosen_ = networks_[static_cast<size_t>(row - 1)];
    selected_ = row;
    key_.clear();
    page_ = 1;
    shown_ = false;
    if (chosen_.security == Security::Open) {
        connect(now);
    } else if (chosen_.security != Security::Unsupported) {
        step_ = Step::Key;
    }
}

void WifiWindow::connect(Clock::time_point now) {
    if (chosen_.security != Security::Open && key_.size() < cdp::wifi::kMinKey) {
        message_ = cdpack::text("wifi.cle_courte");
        return;
    }
    message_.clear();
    if (!cdp::wifi::connect(chosen_, key_, previous_)) {
        message_ = cdpack::text("wifi.non_enregistre");
        return;
    }
    step_ = Step::Connecting;
    since_ = polled_ = now;
}

void WifiWindow::handle(const Command& command, Clock::time_point now) {
    if (step_ == Step::Closed || command.phase != Phase::Tap) {
        return;
    }
    const std::string& name = command.name;
    if (name == "fenetre.fermer") {
        if (step_ == Step::Key) {
            step_ = Step::List;
            message_.clear();
            key_.clear();
        } else {
            close();
        }
    } else if (step_ == Step::Key) {
        if (name == "fenetre.saisie") {
            if (key_.size() + command.text.size() <= cdp::wifi::kMaxKey) {
                key_ += command.text;
                message_.clear();
            }
        } else if (name == "fenetre.effacer" && !key_.empty()) {
            key_.pop_back();
        } else if (name == "fenetre.oeil") {
            shown_ = !shown_;
        } else if (name == "fenetre.page") {
            page_ = page_ % 3 + 1;
        } else if (name == "fenetre.valider") {
            connect(now);
        }
    } else if (step_ == Step::List) {
        if (name == "fenetre.choisir") {
            choose(command.value, now);
        } else if (name == "fenetre.valider") {
            choose(selected_, now);
        } else if (name == "fenetre.defiler") {
            selected_ = std::clamp(selected_ + command.value, 0, static_cast<int>(networks_.size()));
        }
    }
}

void WifiWindow::key(const std::string& name, bool shift, Clock::time_point now) {
    const auto send = [&](const char* command, int value, const std::string& text = {}) {
        handle({command, Phase::Tap, value, text}, now);
    };
    if (name == "Escape") {
        send("fenetre.fermer", 0);
    } else if (name == "Enter") {
        send("fenetre.valider", 0);
    } else if (name == "Backspace") {
        send("fenetre.effacer", 0);
    } else if (name == "ArrowUp" || name == "ArrowDown") {
        send("fenetre.defiler", name == "ArrowUp" ? -1 : 1);
    } else if (name.size() == 1 && static_cast<unsigned char>(name[0]) >= 0x20 &&
               static_cast<unsigned char>(name[0]) < 0x7F) {
        const char c = shift ? static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))) : name[0];
        send("fenetre.saisie", 0, std::string(1, c));
    }
}

} // namespace cdpstyle
