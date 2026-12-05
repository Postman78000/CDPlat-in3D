#include "http.h"

#include "core/curl_certificates.h"

#include <curl/curl.h>

#include <mutex>

namespace cdpusb {

namespace {

struct Transfer {
    std::string body;
    size_t maxBytes{0};
    const std::atomic<bool>* cancel{nullptr};
};

size_t append(char* data, size_t size, size_t count, void* user) {
    Transfer* transfer = static_cast<Transfer*>(user);
    if (transfer->body.size() + size * count > transfer->maxBytes) {
        return 0;      // trop gros : le transfert s'arrête
    }
    transfer->body.append(data, size * count);
    return size * count;
}

int abortWhenCancelled(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const Transfer* transfer = static_cast<const Transfer*>(user);
    return transfer->cancel && transfer->cancel->load() ? 1 : 0;
}

class CurlClient : public IHttpClient {
public:
    CurlClient() {
        static std::once_flag once;
        std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    }

    HttpResponse get(const HttpRequest& request, const std::atomic<bool>* cancel) override {
        HttpResponse response;
        CURL* curl = curl_easy_init();
        if (!curl) {
            return response;
        }
        Transfer transfer;
        transfer.maxBytes = request.maxBytes;
        transfer.cancel = cancel;
        curl_slist* headers = nullptr;
        if (!request.accept.empty()) {
            headers = curl_slist_append(headers, ("Accept: " + request.accept).c_str());
        }
        cdp::useSystemCertificates(curl);
        curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, request.userAgent.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortWhenCancelled);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        const CURLcode result = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        // Une réponse tronquée (trop grosse, coupée) n'est pas une réponse
        if (result == CURLE_OK) {
            response.status = status;
            response.body = std::move(transfer.body);
        }
        return response;
    }
};

} // namespace

std::unique_ptr<IHttpClient> makeCurlClient() { return std::make_unique<CurlClient>(); }

} // namespace cdpusb
