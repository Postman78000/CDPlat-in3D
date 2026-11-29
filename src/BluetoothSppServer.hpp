#ifndef BLUETOOTH_SPP_SERVER_HPP
#define BLUETOOTH_SPP_SERVER_HPP

#include <atomic>
#include <functional>
#include <string>
#include <thread>

class BluetoothSppServer {
public:
    using CommandCallback = std::function<std::string(const std::string&)>;

    BluetoothSppServer();
    ~BluetoothSppServer();

    bool start(CommandCallback callback, int channel = 1);
    void stop();
    bool isRunning() const;

private:
    void configureControllerForIncomingConnections();
    void publishSppService();
    void acceptLoop();
    void clientLoop(int clientFd);

    std::atomic<bool> running_;
    int serverFd_;
    int rfcommChannel_;
    CommandCallback onCommand_;
    std::thread acceptThread_;
};

#endif // BLUETOOTH_SPP_SERVER_HPP