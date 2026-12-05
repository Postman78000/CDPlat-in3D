#pragma once

// Certificats d'autorité pour libcurl. Sous Android, OpenSSL n'a pas de magasin par défaut :
// libcurl doit être dirigée vers celui du système, sans quoi chaque requête HTTPS échoue et le
// tuner reste hors ligne (EF-AND-48). Sans effet ailleurs.
//
// Le répertoire du système (noms hachés à l'ancienne, « 01419da9.0 ») n'est pas retrouvé par
// la recherche par répertoire d'OpenSSL 3 : les certificats sont donc lus un à un et remis à
// libcurl en un seul bloc PEM, en mémoire. Le magasin suivi est celui du système, mis à jour
// avec lui.

#include "platform.h"

#include <curl/curl.h>

#if CDP_OS_ANDROID
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#endif

namespace cdp {

#if CDP_OS_ANDROID
// Concaténation PEM de tous les certificats du magasin système ; vide si illisible
inline const std::string& systemCertificateBundle() {
    static const std::string bundle = [] {
        std::string all;
        std::error_code ec;
        for (const char* dir : {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts"}) {
            if (!std::filesystem::is_directory(dir, ec)) {
                continue;
            }
            for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end;
                 it.increment(ec)) {
                std::ifstream file(it->path(), std::ios::binary);
                std::ostringstream content;
                content << file.rdbuf();
                const std::string text = content.str();
                // Un fichier du magasin : le PEM, puis un commentaire lisible à ignorer
                const size_t begin = text.find("-----BEGIN CERTIFICATE-----");
                const size_t endMark = text.find("-----END CERTIFICATE-----");
                if (begin == std::string::npos || endMark == std::string::npos || endMark < begin) {
                    continue;
                }
                all.append(text, begin, endMark + 25 - begin);
                all += '\n';
            }
            if (!all.empty()) {
                break;
            }
        }
        return all;
    }();
    return bundle;
}
#endif

inline void useSystemCertificates(CURL* curl) {
#if CDP_OS_ANDROID
    const std::string& bundle = systemCertificateBundle();
    if (!bundle.empty()) {
        curl_blob blob;
        blob.data = const_cast<char*>(bundle.data());
        blob.len = bundle.size();
        blob.flags = CURL_BLOB_NOCOPY;   // le bloc est statique : il vit autant que le processus
        curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &blob);
    }
#else
    (void)curl;
#endif
}

} // namespace cdp
