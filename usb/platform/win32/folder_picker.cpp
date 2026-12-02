// Sélecteur de dossier natif sous Windows : IFileOpenDialog en mode « dossier »

#include "usb/sources/folder_picker.h"

#include <windows.h>
#include <shobjidl.h>

namespace cdpusb {

namespace {

class Win32FolderPicker : public IFolderPicker {
public:
    bool available() const override { return true; }

    std::optional<std::filesystem::path> pick(const std::string& title) override {
        const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        std::optional<std::filesystem::path> result;
        IFileOpenDialog* dialog = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&dialog)))) {
            DWORD options = 0;
            dialog->GetOptions(&options);
            dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            const std::filesystem::path wide = std::filesystem::u8path(title);
            dialog->SetTitle(wide.c_str());
            if (SUCCEEDED(dialog->Show(nullptr))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dialog->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                        result = std::filesystem::path(path);
                    }
                    CoTaskMemFree(path);
                    item->Release();
                }
            }
            dialog->Release();
        }
        if (SUCCEEDED(init)) {
            CoUninitialize();
        }
        return result;
    }
};

} // namespace

std::unique_ptr<IFolderPicker> makeFolderPicker() {
    return std::make_unique<Win32FolderPicker>();
}

} // namespace cdpusb
