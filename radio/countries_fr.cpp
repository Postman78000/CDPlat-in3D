// Codes ISO 3166-1 alpha-2 des pays connus. Les noms viennent des clés « pays.<code en minuscules> »
// de messages/<langue>.json (EF-TXT-08) : ils suivent la langue choisie. Table utilisée par la popup
// PAYS et par l'installeur (§7), qui ne dépendent donc pas du réseau
#include "band.h"

#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <cctype>
#include <mutex>

namespace webradio {

const std::vector<Country>& knownCountries() {
    static const char* const kCodes[] = {
            "AD", "AE", "AF", "AG", "AI", "AL", "AM", "AO", "AQ", "AR", "AS", "AT", "AU", "AW",
            "AX", "AZ", "BA", "BB", "BD", "BE", "BF", "BG", "BH", "BI", "BJ", "BL", "BM", "BN",
            "BO", "BQ", "BR", "BS", "BT", "BV", "BW", "BY", "BZ", "CA", "CC", "CD", "CF", "CG",
            "CH", "CI", "CK", "CL", "CM", "CN", "CO", "CR", "CU", "CV", "CW", "CX", "CY", "CZ",
            "DE", "DJ", "DK", "DM", "DO", "DZ", "EC", "EE", "EG", "EH", "ER", "ES", "ET", "FI",
            "FJ", "FK", "FM", "FO", "FR", "GA", "GB", "GD", "GE", "GF", "GG", "GH", "GI", "GL",
            "GM", "GN", "GP", "GQ", "GR", "GS", "GT", "GU", "GW", "GY", "HK", "HM", "HN", "HR",
            "HT", "HU", "ID", "IE", "IL", "IM", "IN", "IO", "IQ", "IR", "IS", "IT", "JE", "JM",
            "JO", "JP", "KE", "KG", "KH", "KI", "KM", "KN", "KP", "KR", "KW", "KY", "KZ", "LA",
            "LB", "LC", "LI", "LK", "LR", "LS", "LT", "LU", "LV", "LY", "MA", "MC", "MD", "ME",
            "MF", "MG", "MH", "MK", "ML", "MM", "MN", "MO", "MP", "MQ", "MR", "MS", "MT", "MU",
            "MV", "MW", "MX", "MY", "MZ", "NA", "NC", "NE", "NF", "NG", "NI", "NL", "NO", "NP",
            "NR", "NU", "NZ", "OM", "PA", "PE", "PF", "PG", "PH", "PK", "PL", "PM", "PN", "PR",
            "PS", "PT", "PW", "PY", "QA", "RE", "RO", "RS", "RU", "RW", "SA", "SB", "SC", "SD",
            "SE", "SG", "SH", "SI", "SJ", "SK", "SL", "SM", "SN", "SO", "SR", "SS", "ST", "SV",
            "SX", "SY", "SZ", "TC", "TD", "TF", "TG", "TH", "TJ", "TK", "TL", "TM", "TN", "TO",
            "TR", "TT", "TV", "TW", "TZ", "UA", "UG", "UM", "US", "UY", "UZ", "VA", "VC", "VE",
            "VG", "VI", "VN", "VU", "WF", "WS", "XK", "YE", "YT", "ZA", "ZM", "ZW",
    };
    // Noms relus quand la langue ou le pack change
    static std::mutex mutex;
    static std::vector<Country> countries;
    static const cdpack::UiResources* owner = nullptr;
    static bool built = false;
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    std::lock_guard<std::mutex> lock(mutex);
    if (!built || owner != resources.get()) {
        built = true;
        owner = resources.get();
        countries.clear();
        for (const char* code : kCodes) {
            std::string key = "pays.";
            for (const char* c = code; *c; ++c) {
                key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
            }
            countries.push_back({code, cdpack::text(key), 0});
        }
    }
    return countries;
}

} // namespace webradio
