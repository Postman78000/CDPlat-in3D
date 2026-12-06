#pragma once

// Certificats d'autorité du système Android, en un seul bloc PEM. Sans effet ailleurs.
//
// Le répertoire du système (noms hachés à l'ancienne, « 01419da9.0 ») n'est pas retrouvé par
// la recherche par répertoire d'OpenSSL 3 : les certificats sont donc lus un à un et réunis en
// un seul bloc PEM, remis à libcurl en mémoire et à FFmpeg par un fichier (SSL_CERT_FILE).

#include "platform.h"

#if CDP_OS_ANDROID
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace cdp {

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

} // namespace cdp
#endif
