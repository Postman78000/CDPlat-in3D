#include "audio_outputs.h"

#include "pcm_output.h"
#include "platform.h"
#include "platform_paths.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#if CDP_AUDIO_ALSA
#include <alsa/asoundlib.h>
#include <cstdlib>
#endif

namespace cdp {
namespace {

namespace fs = std::filesystem;

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string trimmed(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r");
    const size_t last = text.find_last_not_of(" \t\r");
    return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
}

#if CDP_AUDIO_ALSA
// Prise HDMI du Raspberry : « vc4hdmi » ou « vc4hdmi0 » pour HDMI-A-1, « vc4hdmi1 » pour A-2.
// Faux seulement si le noyau dit que rien n'y est branché
bool hdmiConnected(const std::string& id) {
    if (id.rfind("vc4hdmi", 0) != 0) {
        return true;
    }
    const std::string suffix = std::string("-HDMI-A-") + (id == "vc4hdmi1" ? "2" : "1");
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/sys/class/drm", ec)) {
        const std::string name = entry.path().filename().string();
        if (name.size() > suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            std::ifstream status(entry.path() / "status");
            std::string state;
            return !(status >> state) || state != "disconnected";
        }
    }
    return true;
}
#endif

} // namespace

const char* outputId(OutputKind kind) {
    switch (kind) {
        case OutputKind::Jack: return "jack";
        case OutputKind::Usb:  return "usb";
        case OutputKind::Gpio: return "gpio";
        case OutputKind::Hdmi: return "hdmi";
        default:               return "auto";
    }
}

std::optional<OutputKind> parseOutput(const std::string& id) {
    for (const OutputKind kind : kOutputKinds) {
        if (lower(id) == outputId(kind)) {
            return kind;
        }
    }
    return std::nullopt;
}

fs::path audioConfFile() { return settingsDir() / "audio.conf"; }

std::optional<OutputKind> loadOutputChoice(const fs::path& file) {
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        const size_t equal = line.find('=');
        if (equal != std::string::npos && trimmed(line.substr(0, equal)) == "sortie") {
            return parseOutput(trimmed(line.substr(equal + 1)));
        }
    }
    return std::nullopt;
}

bool saveOutputChoice(const fs::path& file, OutputKind kind) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const fs::path partial = fs::path(file) += ".tmp";
    const std::string text = std::string("# Sortie sonore de CDPlat-in3D : auto, jack, usb, gpio ou hdmi\n"
                                         "sortie=") + outputId(kind) + "\n";
#ifdef _WIN32
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        if (!(out << text) || !out.flush()) {
            return false;
        }
    }
#else
    const int out = ::open(partial.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        return false;
    }
    bool ok = ::write(out, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    ok = ::fsync(out) == 0 && ok;
    if (::close(out) != 0 || !ok) {
        return false;
    }
#endif
    fs::rename(partial, file, ec);
    if (ec) {
        return false;
    }
#ifndef _WIN32
    const int folder = ::open(file.parent_path().c_str(), O_RDONLY);
    if (folder >= 0) {
        ::fsync(folder);
        ::close(folder);
    }
#endif
    return true;
}

std::optional<OutputKind> classifyCard(const SoundCard& card) {
    const std::string text = lower(card.id + ' ' + card.name + ' ' + card.driver);
    const auto has = [&](const char* word) { return text.find(word) != std::string::npos; };
    if (has("loopback") || has("dummy")) {
        return std::nullopt;
    }
    if (card.driver == "USB-Audio") {
        return OutputKind::Usb;
    }
    if (has("hdmi")) {
        return OutputKind::Hdmi;
    }
    if (has("headphones") || has("bcm2835")) {
        return OutputKind::Jack;
    }
    for (const char* word : {"hifiberry", "iqaudio", "snd_rpi", "sndrpi", "i2s", "pcm5", "dac"}) {
        if (has(word)) {
            return OutputKind::Gpio;
        }
    }
    return OutputKind::Jack;    // sortie analogique d'un ordinateur
}

std::vector<std::string> outputDevices(OutputKind kind, const std::vector<SoundCard>& cards) {
    std::vector<std::string> devices;
    if (kind == OutputKind::Auto) {
        return devices;
    }
    // Prises HDMI branchées d'abord
    for (const bool connected : {true, false}) {
        for (const SoundCard& card : cards) {
            if (card.connected != connected || classifyCard(card) != kind) {
                continue;
            }
            const std::string whole = "CARD=" + card.id;
            const std::string direct = "plughw:" + whole + ",DEV=" + std::to_string(card.device);
            if (kind == OutputKind::Hdmi && card.id.rfind("vc4hdmi", 0) == 0) {
                // Le HDMI du Raspberry n'accepte que de l'IEC958 : « plughw: » ne convertit pas
                devices.push_back("default:" + whole);
                devices.push_back("plug:'hdmi:" + whole + ",DEV=0'");
            } else {
                if (kind == OutputKind::Gpio) {
                    devices.push_back("default:" + whole);  // partageable entre les appareils
                }
                devices.push_back(direct);
            }
        }
    }
    return devices;
}

std::string mixerCard(const std::string& device) {
    size_t from = device.find("CARD=");
    if (from != std::string::npos) {
        from += 5;
    } else if ((from = device.find("hw:")) != std::string::npos) {
        from += 3;
    } else {
        return std::string();
    }
    return "hw:" + device.substr(from, device.find_first_of(",'", from) - from);
}

std::vector<SoundCard> listSoundCards() {
    std::vector<SoundCard> cards;
#if CDP_AUDIO_ALSA
    int number = -1;
    while (snd_card_next(&number) >= 0 && number >= 0) {
        snd_ctl_t* control = nullptr;
        if (snd_ctl_open(&control, ("hw:" + std::to_string(number)).c_str(), 0) < 0) {
            continue;
        }
        snd_ctl_card_info_t* info = nullptr;
        snd_ctl_card_info_alloca(&info);
        if (snd_ctl_card_info(control, info) >= 0) {
            int device = -1;
            while (snd_ctl_pcm_next_device(control, &device) >= 0 && device >= 0) {
                snd_pcm_info_t* pcm = nullptr;
                snd_pcm_info_alloca(&pcm);
                snd_pcm_info_set_device(pcm, static_cast<unsigned>(device));
                snd_pcm_info_set_subdevice(pcm, 0);
                snd_pcm_info_set_stream(pcm, SND_PCM_STREAM_PLAYBACK);
                if (snd_ctl_pcm_info(control, pcm) < 0) {
                    continue;
                }
                SoundCard card;
                card.id = snd_ctl_card_info_get_id(info);
                card.name = std::string(snd_ctl_card_info_get_name(info)) + ' ' +
                            snd_pcm_info_get_name(pcm);
                card.driver = snd_ctl_card_info_get_driver(info);
                card.device = device;
                card.connected = hdmiConnected(card.id);
                cards.push_back(std::move(card));
            }
        }
        snd_ctl_close(control);
    }
#endif
    return cards;
}

std::vector<std::string> playbackDevices(OutputKind kind) {
    std::vector<std::string> devices;
    if (kind != OutputKind::Auto) {
        devices = outputDevices(kind, listSoundCards());
    }
#if CDP_AUDIO_ALSA   // ni Windows ni Android
    if (devices.empty()) {
        const std::string dac = detectUsbPlaybackDevice();
        if (!dac.empty()) {
            devices.push_back(dac);
        }
    }
#endif
    devices.push_back("default");
    return devices;
}

std::vector<std::string> playbackDevices() {
    static const OutputKind chosen = loadOutputChoice(audioConfFile()).value_or(OutputKind::Auto);
    return playbackDevices(chosen);
}

} // namespace cdp
