#pragma once

// Certificats d'autorité pour libcurl. Sous Android, OpenSSL n'a pas de magasin par défaut :
// libcurl doit être dirigée vers celui du système, sans quoi chaque requête HTTPS échoue et le
// tuner reste hors ligne (EF-AND-48). Sans effet ailleurs

#include "platform.h"

#include <curl/curl.h>

#if CDP_OS_ANDROID
#include <filesystem>
#endif

namespace cdp {

inline void useSystemCertificates(CURL* curl) {
#if CDP_OS_ANDROID
    // Android 14 et plus : magasin mis à jour par le module Conscrypt ; avant : /system
    static const char* const path = [] {
        std::error_code ec;
        for (const char* dir : {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts"}) {
            if (std::filesystem::is_directory(dir, ec)) {
                return dir;
            }
        }
        return static_cast<const char*>(nullptr);
    }();
    if (path) {
        curl_easy_setopt(curl, CURLOPT_CAPATH, path);
    }
#else
    (void)curl;
#endif
}

} // namespace cdp
