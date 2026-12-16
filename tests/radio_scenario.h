#pragma once

// Situations des trois images de référence, produites par la vraie logique
// d'écran avec un moteur simulé

#include "radio_mock_backend.h"

#include "plugins/common/aac/decoder_help.h"
#include "radio/ui/radio_ui_controller.h"

#include <chrono>
#include <memory>

struct RadioScenario {
    MockRadioBackend backend;
    std::unique_ptr<webradio::RadioUiController> ui;
    webradio::RadioUiController::TimePoint now{webradio::RadioUiController::TimePoint{} +
                                               std::chrono::hours(1)};

    // facade : 1 à 3 ; presets : mémoires toutes remplies
    explicit RadioScenario(int facade, bool fullPresets = false) {
        using namespace webradio;
        struct Station_ {
            const char* name;
            const char* title;
            const char* codec;
            int bitrate;
            const char* genre;
            int preset;
            int position;
        };
        static const Station_ kStations[] = {
            {"Nocturne Jazz", "Miles Davis - So What", "MP3", 128, "JAZZ", 2, 2},
            {"Ondes Claires", "Debussy - Clair de lune", "AAC+", 96, "CLASSIQUE", 3, 20},
            {"Rive Gauche Swing", "Django Reinhardt - Minor Swing", "FLAC", 1411, "JAZZ", 1,
             17}};
        const Station_& s = kStations[facade - 1];
        Station station = mockStation(s.position, s.genre);
        station.name = s.name;
        station.codec = s.codec;
        station.bitrate = s.bitrate;
        station.tags = "jazz,soul,groove";

        backend.stored.lastStation = station;
        backend.stored.volume = 42;
        const char* const genres[] = {"JAZZ", "INFO",  "ROCK", "CLASSIQUE",
                                      "\xC3\x89LECTRO", "POP", "MONDE", "SPORT"};
        for (int i = 0; i < 8; ++i) {       // ces façades montrent 8 mémoires
            if (fullPresets || facade == 2 || i == s.preset) {
                backend.stored.presets[i] = mockStation(100 + i, genres[i]);
            }
        }
        backend.stored.presets[s.preset] = station;
        ui = std::make_unique<RadioUiController>(backend, RadioSettings{"FR"}, RadioHooks{});
    }

    void step(int ms = 0) {
        now += std::chrono::milliseconds(ms);
        ui->tick(now);
    }
    void input(webradio::RadioInput::Type type, const std::string& text = {}, int index = 0) {
        ui->enqueueInput({type, text, index, false, false});
        step();
    }
    void tap(const std::string& target) {
        input(webradio::RadioInput::Type::PointerDown, target);
        step(40);
        input(webradio::RadioInput::Type::PointerUp, target);
        step(400);
    }

    // Allumage, bande chargée, puis lecture en direct
    void play(int facade) {
        using namespace webradio;
        tap("power");
        Band band = mockBand("FR", 64);
        const Station current = *backend.stored.lastStation;
        const int position = facade == 1 ? 2 : facade == 2 ? 20 : 17;
        band.stations[position] = current;
        band.zones = {{"JAZZ", 0, 19},      {"ROCK", 19, 9},    {"CLASSIQUE", 28, 9},
                      {"INFO", 37, 8},      {"\xC3\x89LECTRO", 45, 8},
                      {"MONDE", 53, 6},     {"POP", 59, 5}};
        backend.event(RadioEvent::Type::BandLoaded);
        backend.pending.back().band = band;
        backend.pending.back().source = Source::Network;
        step(1600);
        step(100);
        backend.event(RadioEvent::Type::Network);
        backend.pending.back().network = {LinkType::Wifi, 92};
        backend.state(StreamState::Live);
        backend.event(RadioEvent::Type::StreamInfo);
        backend.pending.back().info = {current.codec, current.bitrate, 44100, 2,
                                       current.codec == "FLAC"};
        backend.title(facade == 1   ? "Miles Davis - So What"
                      : facade == 2 ? "Debussy - Clair de lune"
                                    : "Django Reinhardt - Minor Swing");
        backend.current.state = StreamState::Live;
        backend.current.bufferPercent = 72;
        backend.current.bufferSeconds = 5.8;
        backend.current.rateRatio = facade == 3 ? 0.55 : 1.0;
        backend.current.listenSeconds = 167;
        backend.levels = {8,  13, 17, 12, 15, 19, 14, 10, 16, 12,
                          9,  14, 11, 7,  10, 6,  8,  5,  7,  4};
        backend.vu = {-1.0, -4.0};
        for (int i = 0; i < 25; ++i) {
            step(100);
        }
    }
};
