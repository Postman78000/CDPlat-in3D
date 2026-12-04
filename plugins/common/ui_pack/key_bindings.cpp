#include "plugins/common/ui_pack/key_bindings.h"

#include "plugins/common/ui_pack/style_cache.h"

#include <cctype>
#include <map>
#include <vector>

namespace cdpack {

namespace {

struct Bindings {
    // appareil -> contexte -> commande -> touches
    std::map<std::string, std::map<std::string, std::map<std::string, std::vector<std::string>>>> table;
};

void read(const nlohmann::json& doc, Bindings& out, std::vector<std::string>& errors) {
    if (!doc.is_object()) {
        errors.push_back("commun/clavier.json : /  ; attendu : un objet par appareil");
        return;
    }
    for (const auto& device : doc.items()) {
        if (device.key().empty() || device.key()[0] == '_') {
            continue;
        }
        if (!device.value().is_object()) {
            errors.push_back("commun/clavier.json : /" + device.key() + " ; attendu : un objet par contexte");
            continue;
        }
        for (const auto& context : device.value().items()) {
            if (!context.value().is_object()) {
                errors.push_back("commun/clavier.json : /" + device.key() + "/" + context.key() +
                                 " ; attendu : un objet commande -> touches");
                continue;
            }
            for (const auto& command : context.value().items()) {
                if (!command.value().is_array()) {
                    errors.push_back("commun/clavier.json : /" + device.key() + "/" + context.key() + "/" +
                                     command.key() + " ; attendu : une liste de touches");
                    continue;
                }
                for (const auto& key : command.value()) {
                    if (!key.is_string() || key.get<std::string>().empty()) {
                        errors.push_back("commun/clavier.json : /" + device.key() + "/" + context.key() + "/" +
                                         command.key() + " = " + key.dump() + " ; attendu : un nom de touche");
                        continue;
                    }
                    out.table[device.key()][context.key()][command.key()].push_back(key.get<std::string>());
                }
            }
        }
    }
}

bool matches(const std::string& pattern, const std::string& key) {
    if (pattern == "@lettre") {
        return key.size() == 1 && key[0] >= 'a' && key[0] <= 'z';
    }
    if (pattern == "@alphanum") {
        return key.size() == 1 && std::isalnum(static_cast<unsigned char>(key[0])) != 0;
    }
    if (pattern == "@chiffre_1_8") {
        return key.size() == 1 && key[0] >= '1' && key[0] <= '8';
    }
    return pattern == key;
}

} // namespace

std::string keyCommand(const std::string& device, const std::string& context, const std::string& key) {
    const Bindings& bindings = cachedStyle<Bindings>("commun/clavier.json", &read);
    const auto d = bindings.table.find(device);
    if (d == bindings.table.end()) {
        return {};
    }
    const auto c = d->second.find(context);
    if (c == d->second.end()) {
        return {};
    }
    // Les touches exactes l'emportent sur les classes (« " " » avant @alphanum)
    for (const auto& command : c->second) {
        for (const std::string& pattern : command.second) {
            if (pattern[0] != '@' && pattern == key) {
                return command.first;
            }
        }
    }
    for (const auto& command : c->second) {
        for (const std::string& pattern : command.second) {
            if (pattern[0] == '@' && matches(pattern, key)) {
                return command.first;
            }
        }
    }
    return {};
}

} // namespace cdpack
