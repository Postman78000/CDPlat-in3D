#include "theme.h"

#include "core/platform_paths.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "ui_assets.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <mutex>

namespace cdp3d {

namespace fs = std::filesystem;

namespace {

struct State {
    std::vector<Theme> themes;
    std::vector<std::string> errors;
    std::string active{kFallbackThemeId};
    bool chosen{false};
    bool loaded{false};
    unsigned version{0};
    fs::path directory;
};

std::mutex mutex;

State& state() {
    static State s;
    return s;
}

bool readColor(const nlohmann::json& node, const char* key, Rgb& out) {
    if (!node.contains(key) || !node[key].is_array() || node[key].size() != 3) {
        return false;
    }
    int v[3];
    for (int i = 0; i < 3; ++i) {
        if (!node[key][static_cast<size_t>(i)].is_number()) {
            return false;
        }
        v[i] = std::clamp(static_cast<int>(node[key][static_cast<size_t>(i)].get<double>()), 0, 255);
    }
    out = Rgb::bytes(v[0], v[1], v[2]);
    return true;
}

bool parseTheme(const std::string& path, const nlohmann::json& doc, Theme& out, std::string& why) {
    if (!doc.is_object() || doc.value("format", 0) != 1) {
        why = path + " : /format absent ou différent de 1 ; attendu : 1";
        return false;
    }
    out.id = doc.value("id", std::string());
    out.nameKey = doc.value("nom", std::string());
    if (out.id.empty() || out.nameKey.empty()) {
        why = path + " : /id ou /nom absent ; attendu : texte non vide";
        return false;
    }
    if (!parseFinish(doc.value("finition", std::string()), out.finish)) {
        why = path + " : /finition = " + doc.value("finition", std::string()) +
              " ; attendu : champagne, argent, noir ou acajou";
        return false;
    }
    const nlohmann::json& preview = doc.contains("apercu") ? doc["apercu"] : nlohmann::json::object();
    if (!readColor(preview, "facade", out.preview[0]) || !readColor(preview, "voyant", out.preview[1]) ||
        !readColor(preview, "texte", out.preview[2])) {
        why = path + " : /apercu ; attendu : facade, voyant et texte, trois nombres 0..255 chacun";
        return false;
    }
    const nlohmann::json& style = doc.contains("style") ? doc["style"] : nlohmann::json::object();
    out.hasSpecular = readColor(style, "reflets", out.specular);
    out.hasInk = readColor(style, "encre", out.ink);
    out.hasLedOff = readColor(style, "voyant_eteint", out.ledOff);
    if (style.contains("encre_alpha")) {
        if (!style["encre_alpha"].is_number()) {
            why = path + " : /style/encre_alpha ; attendu : nombre entre 0 et 1";
            return false;
        }
        out.inkAlpha = std::clamp(style["encre_alpha"].get<float>(), 0.0f, 1.0f);
        out.hasInkAlpha = true;
    }
    return true;
}

Theme fallbackTheme() {
    Theme t;
    t.id = kFallbackThemeId;
    t.nameKey = "parametres.theme.classique";
    t.finish = Finish::Champagne;
    t.preview[0] = Rgb::bytes(196, 176, 140);
    t.preview[1] = Rgb::bytes(255, 170, 40);
    t.preview[2] = Rgb::bytes(70, 48, 20);
    return t;
}

fs::path stateFileLocked(const State& s) {
    return (s.directory.empty() ? cdp::settingsDir() : s.directory) / "theme.json";
}

void loadLocked(State& s) {
    s = State{s.themes, {}, kFallbackThemeId, false, true, s.version, s.directory};
    s.themes.clear();
    nlohmann::json manifest;
    std::string error;
    std::vector<std::string> paths;
    if (readPackJson("manifest.json", manifest, error) && manifest.contains("entrees") &&
        manifest["entrees"].contains("themes") && manifest["entrees"]["themes"].is_array()) {
        for (const auto& item : manifest["entrees"]["themes"]) {
            if (item.is_string()) {
                paths.push_back(item.get<std::string>());
            }
        }
    }
    for (const std::string& path : paths) {
        nlohmann::json doc;
        Theme theme;
        std::string why;
        if (!readPackJson(path, doc, why) || !parseTheme(path, doc, theme, why)) {
            s.errors.push_back(why);
            std::fprintf(stderr, "[interface] %s\n", why.c_str());
            continue;
        }
        if (std::any_of(s.themes.begin(), s.themes.end(), [&](const Theme& t) { return t.id == theme.id; })) {
            s.errors.push_back(path + " : /id = " + theme.id + " ; attendu : identifiant unique");
            continue;
        }
        s.themes.push_back(theme);
    }
    if (std::none_of(s.themes.begin(), s.themes.end(),
                     [](const Theme& t) { return t.id == kFallbackThemeId; })) {
        s.themes.insert(s.themes.begin(), fallbackTheme());   // repli toujours disponible
    }
    // Thème mémorisé ; inconnu ou illisible : repli sur « classique »
    std::ifstream in(stateFileLocked(s), std::ios::binary);
    if (in) {
        try {
            const nlohmann::json doc = nlohmann::json::parse(in);
            const std::string id = doc.value("theme", std::string());
            if (std::any_of(s.themes.begin(), s.themes.end(), [&](const Theme& t) { return t.id == id; })) {
                s.active = id;
                s.chosen = true;
            } else {
                s.errors.push_back(stateFileLocked(s).string() + " : /theme = " + id +
                                   " ; attendu : un thème du pack ; repli sur " + kFallbackThemeId);
            }
        } catch (const std::exception&) {
            s.errors.push_back(cdpack::journalText("journal.theme.etat_illisible",
                                                       {{"fichier", stateFileLocked(s).string()}}));
        }
    }
}

State& ready() {
    State& s = state();
    if (!s.loaded) {
        loadLocked(s);
    }
    return s;
}

} // namespace

const std::vector<Theme>& themes() {
    std::lock_guard<std::mutex> lock(mutex);
    return ready().themes;
}

std::vector<std::string> themeErrors() {
    std::lock_guard<std::mutex> lock(mutex);
    return ready().errors;
}

const Theme& activeTheme() {
    std::lock_guard<std::mutex> lock(mutex);
    State& s = ready();
    for (const Theme& t : s.themes) {
        if (t.id == s.active) {
            return t;
        }
    }
    return s.themes.front();
}

bool themeChosen() {
    std::lock_guard<std::mutex> lock(mutex);
    return ready().chosen;
}

unsigned themeVersion() {
    std::lock_guard<std::mutex> lock(mutex);
    return ready().version;
}

bool setActiveTheme(const std::string& id, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex);
    State& s = ready();
    if (std::none_of(s.themes.begin(), s.themes.end(), [&](const Theme& t) { return t.id == id; })) {
        error = "thème inconnu : " + id;
        return false;
    }
    s.active = id;
    s.chosen = true;
    ++s.version;
    // Mémorisation : un échec d'écriture ne bloque pas le changement de thème en cours
    const fs::path file = stateFileLocked(s);
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (out) {
        out << nlohmann::json{{"theme", id}}.dump(2) << "\n";
    } else {
        error = "écriture impossible : " + file.string();
    }
    return true;
}

bool themeFinish(Finish& finish) {
    std::lock_guard<std::mutex> lock(mutex);
    State& s = ready();
    if (!s.chosen) {
        return false;
    }
    for (const Theme& t : s.themes) {
        if (t.id == s.active) {
            finish = t.finish;
            return true;
        }
    }
    return false;
}

FinishStyle themedStyle(Finish finish, FinishStyle style) {
    std::lock_guard<std::mutex> lock(mutex);
    State& s = ready();
    if (!s.chosen) {
        return style;
    }
    for (const Theme& t : s.themes) {
        if (t.id == s.active && t.finish == finish) {
            if (t.hasSpecular) style.specular = t.specular;
            if (t.hasInk) style.ink = t.ink;
            if (t.hasInkAlpha) style.inkAlpha = t.inkAlpha;
            if (t.hasLedOff) style.ledOff = t.ledOff;
            break;
        }
    }
    return style;
}

fs::path themeStateFile() {
    std::lock_guard<std::mutex> lock(mutex);
    return stateFileLocked(ready());
}

void setThemeStateDirectory(const fs::path& directory) {
    std::lock_guard<std::mutex> lock(mutex);
    state().directory = directory;
    state().loaded = false;
}

void reloadThemes() {
    std::lock_guard<std::mutex> lock(mutex);
    state().loaded = false;
}

} // namespace cdp3d
