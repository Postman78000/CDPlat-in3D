// Sélecteur de dossier sous Android (EF-AND-37) : le sélecteur du système
// (ACTION_OPEN_DOCUMENT_TREE), appelé par JNI sur CdplatActivity après l'accès aux fichiers. Le
// dossier choisi est converti en chemin de fichier ; l'interface est celle de Windows et de Linux

#include "usb/sources/folder_picker.h"

#include "core/android_bridge.h"

#include <chrono>
#include <thread>

namespace cdpusb {

namespace {

constexpr auto kPollInterval = std::chrono::milliseconds(100);
constexpr auto kMaxWait = std::chrono::minutes(10);

class AndroidFolderPicker : public IFolderPicker {
public:
    std::optional<std::filesystem::path> pick(const std::string&) override {
        namespace android = cdp::android;
        if (android::folderPickerState() != android::PickerState::Idle) {
            android::takeFolderPickerResult();   // reste d'un choix précédent
        }
        if (!android::startFolderPicker()) {
            return std::nullopt;
        }
        const auto limit = std::chrono::steady_clock::now() + kMaxWait;
        while (android::folderPickerState() != android::PickerState::Done) {
            if (std::chrono::steady_clock::now() > limit) {
                return std::nullopt;
            }
            std::this_thread::sleep_for(kPollInterval);
        }
        const std::string path = android::takeFolderPickerResult();
        if (path.empty()) {
            return std::nullopt;
        }
        return std::filesystem::path(path);
    }
    bool available() const override { return true; }
};

} // namespace

std::unique_ptr<IFolderPicker> makeFolderPicker() {
    return std::make_unique<AndroidFolderPicker>();
}

} // namespace cdpusb
