// Sélecteur de dossier sous Android (EF-AND-37).
// Jalon A0 : indisponible. Le sélecteur du système (ACTION_OPEN_DOCUMENT_TREE) sera appelé
// par JNI au jalon A4 ; l'interface est celle de Windows et de Linux

#include "usb/sources/folder_picker.h"

namespace cdpusb {

namespace {

class AndroidFolderPicker : public IFolderPicker {
public:
    std::optional<std::filesystem::path> pick(const std::string&) override { return std::nullopt; }
    bool available() const override { return false; }
};

} // namespace

std::unique_ptr<IFolderPicker> makeFolderPicker() {
    return std::make_unique<AndroidFolderPicker>();
}

} // namespace cdpusb
