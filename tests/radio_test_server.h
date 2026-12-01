#pragma once

// Serveur HTTP local des tests : diffuse un flux de silence (MP3 ou AAC ADTS)
// avec métadonnées ICY, et permet de simuler pannes et coupures

#include "radio_test_data.h"

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <sys/select.h>
  #include <sys/socket.h>
  #include <unistd.h>
#endif

#include <atomic>
#include <chrono>
#include <list>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class TestServer {
public:
#ifdef _WIN32
    using Socket = SOCKET;
#else
    using Socket = int;
#endif

    std::atomic<bool> refusing{false};   // répond 503
    std::atomic<int> cut{0};             // incrémenté : ferme les flux en cours

    TestServer() {
#ifdef _WIN32
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
#endif
        listener_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address));
        listen(listener_, 8);
        socklen_t length = sizeof(address);
        getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &length);
        port_ = ntohs(address.sin_port);
        acceptThread_ = std::thread([this] { acceptLoop(); });
    }

    ~TestServer() {
        stopping_ = true;
        acceptThread_.join();
        for (std::thread& client : clients_) {
            client.join();
        }
        closeSocket(listener_);
#ifdef _WIN32
        WSACleanup();
#endif
    }

    std::string url(const std::string& path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }

    int requests(const std::string& path) {
        std::lock_guard<std::mutex> lock(mutex_);
        int count = 0;
        for (const std::string& request : requests_) {
            count += request.rfind("GET " + path + " ", 0) == 0 ? 1 : 0;
        }
        return count;
    }

    std::string lastRequest() {
        std::lock_guard<std::mutex> lock(mutex_);
        return requests_.empty() ? std::string() : requests_.back();
    }

private:
    static void closeSocket(Socket s) {
#ifdef _WIN32
        closesocket(s);
#else
        close(s);
#endif
    }

    static bool sendAll(Socket s, const std::string& data) {
        size_t done = 0;
        while (done < data.size()) {
#ifdef _WIN32
            const int sent = send(s, data.data() + done, static_cast<int>(data.size() - done), 0);
#else
            const auto sent = send(s, data.data() + done, data.size() - done, MSG_NOSIGNAL);
#endif
            if (sent <= 0) {
                return false;
            }
            done += static_cast<size_t>(sent);
        }
        return true;
    }

    void acceptLoop() {
        while (!stopping_) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(listener_, &set);
            timeval wait{0, 50000};
            if (select(static_cast<int>(listener_) + 1, &set, nullptr, nullptr, &wait) <= 0) {
                continue;
            }
            const Socket client = accept(listener_, nullptr, nullptr);
            clients_.emplace_back([this, client] { serve(client); });
        }
    }

    void serve(Socket client) {
        std::string request;
        char buffer[1024];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 16384) {
            const auto got = recv(client, buffer, sizeof(buffer), 0);
            if (got <= 0) {
                break;
            }
            request.append(buffer, static_cast<size_t>(got));
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            requests_.push_back(request);
        }
        if (refusing || request.rfind("GET /absent ", 0) == 0) {
            sendAll(client, "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\n"
                            "Connection: close\r\n\r\n");
        } else if (request.rfind("GET /liste.pls ", 0) == 0) {
            const std::string body = "[playlist]\nFile1=" + url("/mp3") + "\n";
            sendAll(client, "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) +
                                "\r\nConnection: close\r\n\r\n" + body);
        } else {
            stream(client, request.rfind("GET /aac ", 0) == 0);
        }
        closeSocket(client);
    }

    void stream(Socket client, bool aac) {
        const int generation = cut.load();
        constexpr size_t kMetaInterval = 8192;
        std::string frame = silentMp3Frame();
        double frameSeconds = 1152.0 / 44100;
        if (aac) {
            // En-tête ADTS d'une trame AAC-LC 44,1 kHz stéréo de 13 octets
            const std::vector<uint8_t> raw = silentAacRaw();
            const unsigned char header[] = {0xFF, 0xF1, 0x50, 0x80, 0x01, 0xBF, 0xFC};
            frame.assign(reinterpret_cast<const char*>(header), sizeof(header));
            frame.append(raw.begin(), raw.end());
            frameSeconds = 1024.0 / 44100;
        }
        if (!sendAll(client, std::string("HTTP/1.1 200 OK\r\nContent-Type: ") +
                                 (aac ? "audio/aac" : "audio/mpeg") +
                                 "\r\nicy-metaint: 8192\r\nicy-name: Test\r\n"
                                 "Connection: close\r\n\r\n")) {
            return;
        }
        std::string audio;
        size_t untilMeta = kMetaInterval;
        const auto start = std::chrono::steady_clock::now();
        double sent = 0;
        while (!stopping_ && cut.load() == generation) {
            const double elapsed =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            // Quatre secondes d'avance, puis le rythme réel
            if (sent > elapsed + 4.0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }
            std::string packet;
            audio += frame;
            sent += frameSeconds;
            while (audio.size() >= untilMeta) {
                packet += audio.substr(0, untilMeta);
                audio.erase(0, untilMeta);
                std::string metadata = "StreamTitle='Miles Davis - So What';";
                metadata.resize((metadata.size() + 15) / 16 * 16, '\0');
                packet += static_cast<char>(metadata.size() / 16);
                packet += metadata;
                untilMeta = kMetaInterval;
            }
            packet += audio;
            untilMeta -= audio.size();
            audio.clear();
            if (!sendAll(client, packet)) {
                return;
            }
        }
    }

    Socket listener_{};
    int port_{0};
    std::atomic<bool> stopping_{false};
    std::thread acceptThread_;
    std::list<std::thread> clients_;
    std::mutex mutex_;
    std::vector<std::string> requests_;
};
