#include "BluetoothSppServer.hpp"

#include "../core/platform.h"
#if CDP_HAS_BLUEZ
#include <bluetooth/bluetooth.h>
#include <bluetooth/rfcomm.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "runtime_log.h"

#if CDP_HAS_BLUEZ
namespace {
void runBestEffortCommand(const char* command, const char* label) {
    if (!command || !label) {
        return;
    }

    // Limite de temps : une commande Bluetooth qui ne répond pas (btmgmt sur certaines cartes)
    // ne doit pas bloquer le démarrage du moteur, donc la détection du disque. timeout arrête
    // aussi les processus lancés par la commande
    const std::string bounded = std::string("timeout -k 1 5 ") + command;
    const int rc = std::system(bounded.c_str());
    if (rc != 0) {
        runtime_log::errorf("[BluetoothSPP] %s (rc=%d): %s", label, rc, command);
    }
}
}
#endif

BluetoothSppServer::BluetoothSppServer()
    : running_(false)
    , serverFd_(-1)
    , rfcommChannel_(1) {}

BluetoothSppServer::~BluetoothSppServer() {
    stop();
}

bool BluetoothSppServer::start(CommandCallback callback, int channel) {
#if !CDP_HAS_BLUEZ
    (void)callback;
    (void)channel;
    runtime_log::warningf("[BluetoothSPP] BlueZ headers not available, RFCOMM server disabled");
    return false;
#else
    if (running_) {
        return true;
    }

    if (!callback) {
        return false;
    }

    if (channel <= 0 || channel > 30) {
        channel = 1;
    }

    onCommand_ = std::move(callback);
    rfcommChannel_ = channel;

    configureControllerForIncomingConnections();

    serverFd_ = socket(AF_BLUETOOTH, SOCK_STREAM, BTPROTO_RFCOMM);
    if (serverFd_ < 0) {
        runtime_log::errorf("[BluetoothSPP] socket() failed: %s", std::strerror(errno));
        return false;
    }

    sockaddr_rc localAddr{};
    localAddr.rc_family = AF_BLUETOOTH;
    bdaddr_t anyAddr{};
    bacpy(&localAddr.rc_bdaddr, &anyAddr);
    localAddr.rc_channel = static_cast<uint8_t>(rfcommChannel_);

    const int reuse = 1;
    setsockopt(serverFd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    if (bind(serverFd_, reinterpret_cast<sockaddr*>(&localAddr), sizeof(localAddr)) < 0) {
        runtime_log::errorf("[BluetoothSPP] bind(channel=%d) failed: %s", rfcommChannel_, std::strerror(errno));
        close(serverFd_);
        serverFd_ = -1;
        return false;
    }

    if (listen(serverFd_, 1) < 0) {
        runtime_log::errorf("[BluetoothSPP] listen() failed: %s", std::strerror(errno));
        close(serverFd_);
        serverFd_ = -1;
        return false;
    }

    running_ = true;
    acceptThread_ = std::thread([this]() {
        acceptLoop();
    });

    publishSppService();

    runtime_log::verboseEnvf("[BluetoothSPP] Listening on RFCOMM channel %d\n", rfcommChannel_);
    return true;
#endif
}

void BluetoothSppServer::configureControllerForIncomingConnections() {
#if !CDP_HAS_BLUEZ
    return;
#else
    // Force a receiver/slave-friendly posture so a master remote can discover and connect.
    runBestEffortCommand(
        "bash -lc \"bluetoothctl <<'EOF' >/dev/null 2>&1\n"
        "power on\n"
        "pairable on\n"
        "discoverable on\n"
        "discoverable-timeout 0\n"
        "agent NoInputNoOutput\n"
        "default-agent\n"
        "system-alias cdplayer\n"
        "quit\n"
        "EOF\"",
        "bluetoothctl discoverable/pairable setup failed");

    runBestEffortCommand(
        "bash -lc \"command -v btmgmt >/dev/null 2>&1 && "
        "{ btmgmt -i hci0 power on >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 bredr on >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 connectable on >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 pairable on >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 discoverable on >/dev/null 2>&1 || true; }\"",
        "btmgmt receiver mode setup failed");

    // Legacy fallback: page+inquiry scan and role policy tuned for incoming links.
    runBestEffortCommand(
        "bash -lc \"command -v hciconfig >/dev/null 2>&1 && "
        "{ hciconfig hci0 up >/dev/null 2>&1 || true; "
        "hciconfig hci0 piscan >/dev/null 2>&1 || true; "
        "hciconfig hci0 lm ACCEPT >/dev/null 2>&1 || true; }\"",
        "hciconfig legacy slave/scan setup failed");
#endif
}

void BluetoothSppServer::publishSppService() {
#if !CDP_HAS_BLUEZ
    return;
#else
    // Publish SPP SDP record so master clients can discover RFCOMM channel 1.
    runBestEffortCommand(
        "bash -lc \"command -v sdptool >/dev/null 2>&1 && "
        "sdptool add --channel=1 SP >/dev/null 2>&1 || true\"",
        "sdptool SPP registration failed");
#endif
}

void BluetoothSppServer::stop() {
    if (!running_) {
        return;
    }

    running_ = false;

#if CDP_HAS_BLUEZ
    if (serverFd_ >= 0) {
        close(serverFd_);
        serverFd_ = -1;
    }
#endif

    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }
}

bool BluetoothSppServer::isRunning() const {
    return running_;
}

void BluetoothSppServer::acceptLoop() {
#if !CDP_HAS_BLUEZ
    return;
#else
    while (running_) {
        if (serverFd_ < 0) {
            break;
        }

        const int listenFd = serverFd_;
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(listenFd, &readfds);

        timeval timeout{};
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        const int sel = select(listenFd + 1, &readfds, nullptr, nullptr, &timeout);
        if (!running_) {
            break;
        }
        if (sel <= 0 || !FD_ISSET(listenFd, &readfds)) {
            continue;
        }

        sockaddr_rc remoteAddr{};
        socklen_t opt = sizeof(remoteAddr);
        const int clientFd = accept(listenFd, reinterpret_cast<sockaddr*>(&remoteAddr), &opt);
        if (clientFd < 0) {
            if (running_) {
                runtime_log::errorf("[BluetoothSPP] accept() failed: %s", std::strerror(errno));
            }
            continue;
        }

        char remoteAddress[19] = {0};
        ba2str(&remoteAddr.rc_bdaddr, remoteAddress);
        runtime_log::verboseEnvf("[BluetoothSPP] Client connected: %s\n", remoteAddress);

        clientLoop(clientFd);

        close(clientFd);
        runtime_log::verboseEnvf("[BluetoothSPP] Client disconnected: %s\n", remoteAddress);
    }
#endif
}

void BluetoothSppServer::clientLoop(int clientFd) {
#if !CDP_HAS_BLUEZ
    (void)clientFd;
#else
    std::string lineBuffer;
    std::array<char, 256> buf{};

    while (running_) {
        const ssize_t readBytes = read(clientFd, buf.data(), buf.size());
        if (readBytes == 0) {
            break;
        }
        if (readBytes < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            break;
        }

        lineBuffer.append(buf.data(), static_cast<size_t>(readBytes));

        size_t pos = std::string::npos;
        while ((pos = lineBuffer.find_first_of("\r\n")) != std::string::npos) {
            std::string cmd = lineBuffer.substr(0, pos);

            size_t eraseLen = 1;
            while (pos + eraseLen < lineBuffer.size() &&
                   (lineBuffer[pos + eraseLen] == '\r' || lineBuffer[pos + eraseLen] == '\n')) {
                ++eraseLen;
            }
            lineBuffer.erase(0, pos + eraseLen);

            cmd.erase(cmd.begin(), std::find_if(cmd.begin(), cmd.end(), [](unsigned char c) {
                return !std::isspace(c);
            }));
            cmd.erase(std::find_if(cmd.rbegin(), cmd.rend(), [](unsigned char c) {
                return !std::isspace(c);
            }).base(), cmd.end());

            if (!cmd.empty() && onCommand_) {
                std::string response = onCommand_(cmd);
                if (!response.empty()) {
                    if (response.back() != '\n') {
                        response.push_back('\n');
                    }

                    const char* data = response.c_str();
                    size_t total = response.size();
                    size_t sent = 0;
                    while (sent < total && running_) {
                        const ssize_t written = write(clientFd, data + sent, total - sent);
                        if (written < 0) {
                            if (errno == EINTR) {
                                continue;
                            }
                            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                                continue;
                            }
                            break;
                        }
                        if (written == 0) {
                            break;
                        }
                        sent += static_cast<size_t>(written);
                    }
                }
            }
        }
    }
#endif
}
