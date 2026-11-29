#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

int main(int argc, char** argv) {
    int timeout = 8; // seconds
    if (argc > 1) {
        timeout = std::atoi(argv[1]);
        if (timeout <= 0) {
            timeout = 8;
        }
    }

    int dev_id = hci_get_route(nullptr);
    if (dev_id < 0) {
        std::perror("hci_get_route");
        return 1;
    }

    int sock = hci_open_dev(dev_id);
    if (sock < 0) {
        std::perror("hci_open_dev");
        return 1;
    }

    const int max_rsp = 255;
    inquiry_info* info = static_cast<inquiry_info*>(std::calloc(max_rsp, sizeof(inquiry_info)));
    if (!info) {
        std::perror("calloc");
        close(sock);
        return 1;
    }

    // hci_inquiry timeout uses 1.28s units
    int len = timeout > 0 ? (timeout * 1000) / 1280 : 8;
    if (len <= 0) {
        len = 8;
    }

    int num_rsp = hci_inquiry(dev_id, len, max_rsp, nullptr, &info, IREQ_CACHE_FLUSH);
    if (num_rsp < 0) {
        std::perror("hci_inquiry");
        std::free(info);
        close(sock);
        return 1;
    }

    std::printf("Found %d device(s):\n", num_rsp);
    for (int i = 0; i < num_rsp; ++i) {
        char addr[19] = {0};
        char name[248] = {0};
        ba2str(&info[i].bdaddr, addr);

        if (hci_read_remote_name(sock, &info[i].bdaddr, sizeof(name), name, 0) < 0) {
            std::snprintf(name, sizeof(name), "[unknown]");
        }

        std::printf("- %s  %s\n", addr, name);
    }

    std::free(info);
    close(sock);
    return 0;
}
