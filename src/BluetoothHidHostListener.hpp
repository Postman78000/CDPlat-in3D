#ifndef BLUETOOTH_HID_HOST_LISTENER_HPP
#define BLUETOOTH_HID_HOST_LISTENER_HPP

#include <atomic>
#include <functional>
#include <string>
#include <thread>

class BluetoothHidHostListener {
public:
    using KeyEventCallback = std::function<void(int keyCode, int keyValue, const std::string& deviceName)>;

    BluetoothHidHostListener();
    ~BluetoothHidHostListener();

    bool start(KeyEventCallback callback, const std::string& preferredDeviceName = std::string());
    void stop();
    bool isRunning() const;

private:
    void listenLoop();

    std::atomic<bool> running_;
    KeyEventCallback callback_;
    std::string preferredDeviceName_;
    std::thread listenThread_;
};

#endif // BLUETOOTH_HID_HOST_LISTENER_HPP