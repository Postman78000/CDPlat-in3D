#pragma once

// Explorateur de dossiers de l'interface 2D (issue #34) : sans bureau (Raspberry Pi en framebuffer),
// ni zenity ni kdialog. Le lecteur USB demande un dossier par IFolderPicker::pick, appelé depuis un fil
// à part ; l'explorateur attend alors que l'interface, qui l'affiche sur l'afficheur du lecteur,
// l'actionne (move, enter, up) puis valide (choose) ou abandonne (cancel).

#include "usb/sources/folder_picker.h"

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace fb2d {

class FolderBrowser : public cdpusb::IFolderPicker {
public:
    // `start` : dossier où s'ouvre l'explorateur (le dossier personnel par défaut)
    explicit FolderBrowser(std::filesystem::path start = {});
    ~FolderBrowser() override;

    bool available() const override { return true; }
    // Bloque jusqu'au choix ; nullopt : abandon
    std::optional<std::filesystem::path> pick(const std::string& title) override;

    // Côté interface : tous ces appels viennent d'un même fil
    bool active() const;
    // Change à chaque modification visible
    unsigned revision() const;
    std::filesystem::path current() const;
    // Noms des sous-dossiers du dossier courant, triés
    std::vector<std::string> entries() const;
    int selected() const;
    void select(int index);
    void move(int delta);
    void enter();          // ouvre le sous-dossier sélectionné
    void up();             // remonte au dossier parent
    void choose();         // valide le dossier courant
    void cancel();
    // Libère un pick() en attente, à la fermeture
    void shutdown();

private:
    void refresh();        // relit le dossier courant

    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::filesystem::path start_;
    std::filesystem::path current_;
    std::vector<std::string> entries_;
    int selected_{0};
    unsigned revision_{0};
    bool active_{false};
    bool closing_{false};
    bool decided_{false};
    std::optional<std::filesystem::path> result_;
};

} // namespace fb2d
