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

#include "system_certificates.h"

namespace cdp {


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
