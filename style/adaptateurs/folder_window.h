#pragma once

// Explorateur de dossiers dessiné par le style, pour les machines sans sélecteur du système
// (Raspberry sans bureau). Le lecteur USB l'appelle comme le sélecteur natif : pick() attend,
// sur son fil, que l'hôte ait fait parcourir les dossiers à l'utilisateur

#include "style/contrat/contract.h"
#include "usb/sources/folder_picker.h"

#include <condition_variable>
#include <mutex>

namespace cdpstyle {

class FolderWindow : public cdpusb::IFolderPicker {
public:
    struct Labels {
        std::string places, choose, parent;
    };
    // `places` : points de départ proposés ; ceux qui n'existent pas sont ignorés
    FolderWindow(Labels labels, std::vector<std::filesystem::path> places);

    std::optional<std::filesystem::path> pick(const std::string& title) override;
    bool available() const override { return true; }

    // Côté hôte
    bool isOpen() const;
    Window window() const;
    void handle(const Command& command);
    void key(const std::string& name);
    void cancel();          // ferme sans choisir et libère pick()
    void shutdown();        // cancel(), et tout appel suivant rend la main aussitôt

private:
    struct Entry {
        std::string text;
        std::filesystem::path path;
        bool choose{false};
    };
    void show(const std::filesystem::path& folder);     // vide : les points de départ
    void activate(int index);
    void finish(std::optional<std::filesystem::path> result);

    const Labels labels_;
    const std::vector<std::filesystem::path> places_;
    mutable std::mutex mutex_;
    std::condition_variable done_;
    bool open_{false};
    bool closed_{false};
    std::filesystem::path current_;
    std::vector<Entry> entries_;
    int selected_{0};
    std::optional<std::filesystem::path> result_;
};

} // namespace cdpstyle
