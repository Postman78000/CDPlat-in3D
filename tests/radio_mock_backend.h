#pragma once

// Moteur simulé pour les tests de la logique d'écran et du rendu du tuner :
// il note les commandes reçues et livre les événements qu'on lui confie

#include "radio/radio_backend.h"

#include <string>
#include <vector>

class MockRadioBackend : public webradio::IRadioBackend {
public:
    webradio::RadioState stored;
    webradio::RadioState saved;
    int saves{0};
    std::vector<std::string> calls;   // commandes, dans l'ordre
    std::vector<webradio::RadioEvent> pending;
    webradio::StreamSnapshot current;
    std::vector<int> levels;

    webradio::RadioState loadState() override { return stored; }
    void saveState(const webradio::RadioState& state) override {
        saved = state;
        ++saves;
    }
    void play(const webradio::Station& s) override { calls.push_back("play " + s.uuid); }
    void pause() override { calls.push_back("pause"); }
    void stop() override { calls.push_back("stop"); }
    void setVolume(int v) override { calls.push_back("volume " + std::to_string(v)); }
    void setMuted(bool m) override { calls.push_back(m ? "muet" : "son"); }
    void requestBand(const std::string& c) override { calls.push_back("bande " + c); }
    void requestFullList(const std::string& c) override { calls.push_back("tout " + c); }
    void requestCountries() override { calls.push_back("pays"); }
    void requestLogo(const webradio::Station& s) override { calls.push_back("logo " + s.uuid); }
    std::vector<std::string> thumbnails;   // stations dont la miniature a été demandée
    void requestThumbnail(const webradio::Station& s) override { thumbnails.push_back(s.uuid); }
    std::vector<webradio::RadioEvent> takeEvents() override {
        std::vector<webradio::RadioEvent> out;
        out.swap(pending);
        return out;
    }
    webradio::StreamSnapshot snapshot() override { return current; }
    std::vector<int> spectrumLevels() override { return levels; }
    std::array<double, 2> vu{-120.0, -120.0};
    std::array<double, 2> vuLevels() override { return vu; }

    // Commandes de lecture seulement, pour comparer deux scénarios
    std::vector<std::string> commands() const {
        std::vector<std::string> out;
        for (const std::string& call : calls) {
            if (call.rfind("logo ", 0) != 0) {
                out.push_back(call);
            }
        }
        return out;
    }
    int count(const std::string& prefix) const {
        int total = 0;
        for (const std::string& call : calls) {
            total += call.rfind(prefix, 0) == 0 ? 1 : 0;
        }
        return total;
    }

    void event(webradio::RadioEvent::Type type) {
        webradio::RadioEvent e;
        e.type = type;
        pending.push_back(e);
    }
    void state(webradio::StreamState s) {
        event(webradio::RadioEvent::Type::StreamState);
        pending.back().state = s;
    }
    void title(const std::string& text) {
        event(webradio::RadioEvent::Type::Title);
        pending.back().text = text;
    }
};

inline webradio::Station mockStation(int index, const std::string& genre = "JAZZ") {
    webradio::Station s;
    s.uuid = "s" + std::to_string(index);
    s.name = "Station " + std::to_string(index);
    s.url = "http://exemple/" + std::to_string(index);
    s.codec = "MP3";
    s.bitrate = 128;
    s.tags = "jazz,soul,groove,extra";
    s.genre = genre;
    return s;
}

inline webradio::Band mockBand(const std::string& country, int count) {
    webradio::Band band;
    band.country = country;
    for (int i = 0; i < count; ++i) {
        band.stations.push_back(mockStation(i, i < count / 2 ? "JAZZ" : "POP"));
    }
    band.zones = {{"JAZZ", 0, count / 2}, {"POP", count / 2, count - count / 2}};
    return band;
}
