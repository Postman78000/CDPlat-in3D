// Surveillance des clés USB sous Windows (EF-SRC-01, EF-SRC-12) : fenêtre cachée de
// premier niveau sur son propre fil (les messages de volume ne sont pas envoyés
// aux fenêtres « message-only »), WM_DEVICECHANGE, puis relecture de l'état des
// volumes. Une poignée sur chaque volume est enregistrée pour recevoir la demande
// d'éjection (DBT_DEVICEQUERYREMOVE)

#include "usb/sources/device_watcher.h"
#include "usb/messages/messages.h"
#include "usb/sources/key_tracker.h"

#include "core/platform_paths.h"

#include <windows.h>
#include <dbt.h>
#include <winioctl.h>

#include <condition_variable>
#include <cstdio>
#include <cwctype>
#include <map>
#include <mutex>
#include <thread>

namespace cdpusb {

namespace {

constexpr wchar_t kWindowClass[] = L"CDPlatIn3DUsbWatcher";

std::string toUtf8(const std::wstring& text) {
    return cdp::pathToUtf8(std::filesystem::path(text));
}

bool isUsbBus(wchar_t letter) {
    const wchar_t path[] = {L'\\', L'\\', L'.', L'\\', letter, L':', 0};
    HANDLE device = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                0, nullptr);
    if (device == INVALID_HANDLE_VALUE) {
        return false;
    }
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    alignas(STORAGE_DEVICE_DESCRIPTOR) char buffer[1024] = {};
    DWORD returned = 0;
    const BOOL ok = DeviceIoControl(device, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query),
                                    buffer, sizeof(buffer), &returned, nullptr);
    CloseHandle(device);
    return ok && reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(buffer)->BusType == BusTypeUsb;
}

// Volumes qui sont des clés USB : amovibles, ou fixes sur un bus USB ; ni le
// disque système, ni les lecteurs sans média (EF-SRC-01)
std::vector<UsbKey> snapshot() {
    std::vector<UsbKey> keys;
    const UINT previous = SetErrorMode(SEM_FAILCRITICALERRORS);
    wchar_t windows[MAX_PATH] = {};
    GetWindowsDirectoryW(windows, MAX_PATH);
    const wchar_t systemDrive = windows[0] ? static_cast<wchar_t>(towupper(windows[0])) : L'C';
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(mask & (1u << i))) {
            continue;
        }
        const wchar_t letter = static_cast<wchar_t>(L'A' + i);
        if (letter == systemDrive) {
            continue;
        }
        const wchar_t root[] = {letter, L':', L'\\', 0};
        const UINT type = GetDriveTypeW(root);
        if (type != DRIVE_REMOVABLE && !(type == DRIVE_FIXED && isUsbBus(letter))) {
            continue;
        }
        wchar_t label[MAX_PATH + 1] = {};
        DWORD serial = 0;
        if (!GetVolumeInformationW(root, label, MAX_PATH, &serial, nullptr, nullptr, nullptr, 0)) {
            continue;                                   // pas de média
        }
        UsbKey key;
        char id[32];
        std::snprintf(id, sizeof(id), "%08lX", static_cast<unsigned long>(serial));
        key.id = serial != 0 ? std::string(id) : std::string("lecteur-") + static_cast<char>(letter);
        key.label = label[0] ? toUtf8(label) : message("cle.usb_lettre", {{"lettre", std::string(1, static_cast<char>(letter))}});
        key.root = root;
        key.kind = UsbKey::Kind::Physical;
        key.online = true;
        keys.push_back(std::move(key));
    }
    SetErrorMode(previous);
    return keys;
}

class Win32Watcher : public IDeviceWatcher {
public:
    ~Win32Watcher() override { stop(); }

    std::vector<UsbKey> enumerate() override { return snapshot(); }

    void start(std::function<void(const DeviceEvent&)> callback) override {
        if (thread_.joinable()) {
            return;
        }
        callback_ = std::move(callback);
        thread_ = std::thread([this] { run(); });
        std::unique_lock<std::mutex> lock(mutex_);
        ready_.wait(lock, [&] { return ready_flag_; });
    }

    void stop() override {
        if (!thread_.joinable()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (window_) {
                PostMessageW(window_, WM_CLOSE, 0, 0);
            }
        }
        thread_.join();
    }

private:
    struct Registration {
        HANDLE volume{INVALID_HANDLE_VALUE};
        HDEVNOTIFY notification{nullptr};
        UsbKey key;
    };

    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<Win32Watcher*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
            return DefWindowProcW(window, message, wParam, lParam);
        }
        if (self) {
            if (message == WM_DEVICECHANGE) {
                return self->onDeviceChange(wParam, lParam);
            }
            if (message == WM_CLOSE) {
                DestroyWindow(window);
                return 0;
            }
            if (message == WM_DESTROY) {
                PostQuitMessage(0);
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    void emit(const DeviceEvent& event) {
        if (callback_) {
            callback_(event);
        }
    }

    void refresh() {
        const std::vector<UsbKey> present = snapshot();
        for (const DeviceEvent& event : tracker_.update(present)) {
            if (event.type == DeviceEvent::Type::Removed) {
                unregister(event.key.id);
            } else {
                registerVolume(event.key);
            }
            emit(event);
        }
    }

    void registerVolume(const UsbKey& key) {
        if (registrations_.count(key.id) || key.root.empty()) {
            return;
        }
        const std::wstring letter = key.root.wstring().substr(0, 2);        // « E: »
        const std::wstring path = L"\\\\.\\" + letter;
        HANDLE volume = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (volume == INVALID_HANDLE_VALUE) {
            return;
        }
        DEV_BROADCAST_HANDLE filter{};
        filter.dbch_size = sizeof(filter);
        filter.dbch_devicetype = DBT_DEVTYP_HANDLE;
        filter.dbch_handle = volume;
        HDEVNOTIFY notification = RegisterDeviceNotificationW(window_, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (!notification) {
            CloseHandle(volume);
            return;
        }
        registrations_[key.id] = {volume, notification, key};
    }

    void unregister(const std::string& id) {
        const auto found = registrations_.find(id);
        if (found == registrations_.end()) {
            return;
        }
        UnregisterDeviceNotification(found->second.notification);
        CloseHandle(found->second.volume);
        registrations_.erase(found);
    }

    LRESULT onDeviceChange(WPARAM wParam, LPARAM lParam) {
        const auto* header = reinterpret_cast<const DEV_BROADCAST_HDR*>(lParam);
        if (header && header->dbch_devicetype == DBT_DEVTYP_HANDLE) {
            const auto* handle = reinterpret_cast<const DEV_BROADCAST_HANDLE*>(lParam);
            for (auto it = registrations_.begin(); it != registrations_.end(); ++it) {
                if (it->second.notification != handle->dbch_hdevnotify) {
                    continue;
                }
                if (wParam == DBT_DEVICEQUERYREMOVE) {
                    // Le système attend : tous les fichiers de la clé doivent être
                    // fermés avant de rendre la main (EF-SRC-12)
                    const UsbKey key = it->second.key;
                    emit({DeviceEvent::Type::RemovalRequested, key});
                    unregister(key.id);
                    return TRUE;
                }
                if (wParam == DBT_DEVICEQUERYREMOVEFAILED) {
                    const UsbKey key = it->second.key;
                    unregister(key.id);
                    registerVolume(key);
                }
                break;
            }
            if (wParam == DBT_DEVICEREMOVECOMPLETE) {
                refresh();
            }
            return TRUE;
        }
        switch (wParam) {
        case DBT_DEVICEARRIVAL:
        case DBT_DEVICEREMOVECOMPLETE:
        case DBT_DEVNODES_CHANGED:
            refresh();
            break;
        default:
            break;
        }
        return TRUE;
    }

    void run() {
        WNDCLASSEXW cls{};
        cls.cbSize = sizeof(cls);
        cls.lpfnWndProc = &Win32Watcher::proc;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = kWindowClass;
        RegisterClassExW(&cls);
        // Fenêtre de premier niveau, jamais affichée
        HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, L"", WS_OVERLAPPED, 0, 0, 0, 0,
                                      nullptr, nullptr, cls.hInstance, this);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            window_ = window;
            ready_flag_ = true;
        }
        ready_.notify_all();
        if (window) {
            window_ = window;
            tracker_.update(snapshot());                // état de départ, sans événement
            for (const UsbKey& key : tracker_.current()) {
                registerVolume(key);
            }
            MSG message;
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            while (!registrations_.empty()) {
                unregister(registrations_.begin()->first);
            }
        }
        std::lock_guard<std::mutex> lock(mutex_);
        window_ = nullptr;
        UnregisterClassW(kWindowClass, cls.hInstance);
    }

    std::function<void(const DeviceEvent&)> callback_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable ready_;
    bool ready_flag_{false};
    HWND window_{nullptr};
    KeyTracker tracker_;
    std::map<std::string, Registration> registrations_;
};

} // namespace

std::unique_ptr<IDeviceWatcher> makeDeviceWatcher() {
    return std::make_unique<Win32Watcher>();
}

} // namespace cdpusb
