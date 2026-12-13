#include "preset_store.h"

#include "config.h"
#include "files.h"
#include "core/platform_paths.h"
#include "core/sqlite_statement.h"
#include "core/user_db.h"

#include <algorithm>
#include <system_error>

namespace fs = std::filesystem;

namespace webradio {

int RadioState::presetOf(const std::string& uuid) const {
    if (uuid.empty()) {
        return -1;
    }
    for (int i = 0; i < kPresets; ++i) {
        if (presets[i] && presets[i]->uuid == uuid) {
            return i;
        }
    }
    return -1;
}

namespace {

constexpr const char* kImportSource = "radio-etat-json";

std::optional<Station> station(const nlohmann::json& value) {
    const Station s = Station::fromJson(value);
    return s.valid() ? std::optional<Station>(s) : std::nullopt;
}

bool createSchema(cdp::UserDb& db) {
    return db.exec("CREATE TABLE IF NOT EXISTS radio_state (key TEXT PRIMARY KEY, value TEXT NOT NULL)") &&
           db.exec("CREATE TABLE IF NOT EXISTS radio_stations (uuid TEXT PRIMARY KEY, name TEXT NOT NULL, "
                   "url TEXT NOT NULL, url_resolved TEXT NOT NULL, favicon TEXT NOT NULL, tags TEXT NOT NULL, "
                   "country_code TEXT NOT NULL, codec TEXT NOT NULL, bitrate INTEGER NOT NULL, "
                   "hls INTEGER NOT NULL, last_check_ok INTEGER NOT NULL, click_count INTEGER NOT NULL, "
                   "genre TEXT NOT NULL)") &&
           db.exec("CREATE TABLE IF NOT EXISTS radio_presets (slot INTEGER PRIMARY KEY, "
                   "uuid TEXT NOT NULL)");
}

bool setValue(cdp::UserDb& db, const char* key, const std::string& value) {
    cdp::SqlStatement st(db.handle(), "INSERT OR REPLACE INTO radio_state (key, value) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    st.bindText(value);
    return st.step() == SQLITE_DONE;
}

bool writeStation(cdp::UserDb& db, const Station& s) {
    cdp::SqlStatement st(db.handle(),
                         "INSERT OR REPLACE INTO radio_stations (uuid, name, url, url_resolved, favicon, tags, "
                         "country_code, codec, bitrate, hls, last_check_ok, click_count, genre) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(s.uuid);
    st.bindText(s.name);
    st.bindText(s.url);
    st.bindText(s.urlResolved);
    st.bindText(s.favicon);
    st.bindText(s.tags);
    st.bindText(s.countryCode);
    st.bindText(s.codec);
    st.bindInt(s.bitrate);
    st.bindInt(s.hls ? 1 : 0);
    st.bindInt(s.lastCheckOk ? 1 : 0);
    st.bindInt(s.clickCount);
    st.bindText(s.genre);
    return st.step() == SQLITE_DONE;
}

// Écrit tout l'état en une transaction
bool writeState(cdp::UserDb& db, const RadioState& state) {
    if (!db.exec("BEGIN")) {
        return false;
    }
    bool ok = setValue(db, "volume", std::to_string(state.volume)) &&
              setValue(db, "muted", state.muted ? "1" : "0") &&
              setValue(db, "active_country", state.activeCountry) &&
              setValue(db, "auto_resume", state.autoResume ? "1" : "0") && db.exec("DELETE FROM radio_presets");
    for (int slot = 0; ok && slot < kPresets; ++slot) {
        const auto& preset = state.presets[static_cast<size_t>(slot)];
        if (!preset) {
            continue;
        }
        ok = writeStation(db, *preset);
        if (ok) {
            cdp::SqlStatement st(db.handle(), "INSERT INTO radio_presets (slot, uuid) VALUES (?, ?)");
            ok = st.ok();
            if (ok) {
                st.bindInt(slot);
                st.bindText(preset->uuid);
                ok = st.step() == SQLITE_DONE;
            }
        }
    }
    if (ok) {
        if (state.lastStation) {
            ok = writeStation(db, *state.lastStation) && setValue(db, "last_station", state.lastStation->uuid);
        } else {
            ok = db.exec("DELETE FROM radio_state WHERE key='last_station'");
        }
    }
    // Les stations qui ne sont plus mémorisées ni la dernière écoutée n'ont plus lieu d'être
    ok = ok && db.exec("DELETE FROM radio_stations WHERE uuid NOT IN (SELECT uuid FROM radio_presets) "
                       "AND uuid NOT IN (SELECT value FROM radio_state WHERE key='last_station')");
    if (!ok || !db.exec("COMMIT")) {
        db.exec("ROLLBACK");
        return false;
    }
    return true;
}

Station readStation(cdp::SqlStatement& st) {
    Station s;
    s.uuid = st.text();
    s.name = st.text();
    s.url = st.text();
    s.urlResolved = st.text();
    s.favicon = st.text();
    s.tags = st.text();
    s.countryCode = st.text();
    s.codec = st.text();
    s.bitrate = static_cast<int>(st.integer());
    s.hls = st.integer() != 0;
    s.lastCheckOk = st.integer() != 0;
    s.clickCount = st.integer();
    s.genre = st.text();
    return s;
}

const char* const kStationColumns =
    "s.uuid, s.name, s.url, s.url_resolved, s.favicon, s.tags, s.country_code, s.codec, s.bitrate, s.hls, "
    "s.last_check_ok, s.click_count, s.genre";

std::string valueOf(cdp::UserDb& db, const char* key) {
    cdp::SqlStatement st(db.handle(), "SELECT value FROM radio_state WHERE key=?");
    if (!st.ok()) {
        return std::string();
    }
    st.bindText(key);
    if (st.step() != SQLITE_ROW) {
        return std::string();
    }
    st.startRow();
    return st.text();
}

bool hasState(cdp::UserDb& db) {
    cdp::SqlStatement st(db.handle(), "SELECT count(*) FROM radio_state");
    if (!st.ok() || st.step() != SQLITE_ROW) {
        return false;
    }
    st.startRow();
    return st.integer() > 0;
}

} // namespace

bool PresetStore::parseLegacy(const std::string& content, RadioState& state) {
    const nlohmann::json root = nlohmann::json::parse(content, nullptr, false);
    if (!root.is_object() || root.value("version", nlohmann::json()) != 1) {
        return false;
    }
    const auto get = [&](const char* key) {
        const auto it = root.find(key);
        return it == root.end() ? nlohmann::json() : *it;
    };
    if (get("volume").is_number_integer()) {
        state.volume = std::clamp(get("volume").get<int>(), 0, 100);
    }
    if (get("muet").is_boolean()) {
        state.muted = get("muet").get<bool>();
    }
    if (get("pays_actif").is_string() && isCountryCode(get("pays_actif").get<std::string>())) {
        state.activeCountry = get("pays_actif").get<std::string>();
    }
    if (get("reprise_auto").is_boolean()) {
        state.autoResume = get("reprise_auto").get<bool>();
    }
    state.lastStation = station(get("derniere_station"));
    const nlohmann::json presets = get("memoires");
    if (presets.is_array()) {
        for (int i = 0; i < kPresets && i < static_cast<int>(presets.size()); ++i) {
            state.presets[static_cast<size_t>(i)] = station(presets[static_cast<size_t>(i)]);
        }
    }
    return true;
}

PresetStore::PresetStore(fs::path dbFile, fs::path legacyFile)
    : dbFile_(std::move(dbFile)), legacyFile_(std::move(legacyFile)) {}

PresetStore::~PresetStore() = default;

void PresetStore::close() const {
    std::lock_guard<std::mutex> lock(mutex_);
    db_.reset();
}

// Appelée avec `mutex_` pris. nullptr : base indisponible (`warning` dit pourquoi)
cdp::UserDb* PresetStore::database(std::string& warning) const {
    if (db_) {
        return db_.get();
    }
    std::string error;
    std::unique_ptr<cdp::UserDb> db =
        cdp::UserDb::open(dbFile_.empty() ? cdp::userDbFile() : dbFile_, error);
    if (!db) {
        warning = "base de l'utilisateur indisponible, valeurs par défaut du tuner : " + error;
        return nullptr;
    }
    if (db->recreated()) {
        warning = "base de l'utilisateur illisible, recréée (ancien fichier : « .corrompue »)";
    }
    cdp::UserDb::Domain domain;
    domain.name = "radio";
    domain.version = 1;
    domain.create = &createSchema;
    domain.migrate = [](cdp::UserDb&, int) { return false; };
    const cdp::UserDb::Schema schema = db->ensureDomain(domain, error);
    if (schema == cdp::UserDb::Schema::Failed) {
        warning = "base de l'utilisateur : " + error;
        return nullptr;
    }
    // Première ouverture après la mise à jour : l'ancien état est repris, puis laissé en place
    std::error_code ec;
    if (schema != cdp::UserDb::Schema::Newer && !legacyFile_.empty() && !db->imported(kImportSource) &&
        fs::exists(legacyFile_, ec)) {
        std::string content;
        RadioState state;
        if (readFile(legacyFile_, content) && parseLegacy(content, state)) {
            if (hasState(*db) || writeState(*db, state)) {
                db->markImported(kImportSource);
            }
        } else {
            warning = "ancien état du tuner illisible, ignoré (fichier conservé : " +
                      cdp::pathToUtf8(legacyFile_) + ")";
            db->markImported(kImportSource);
        }
    }
    db_ = std::move(db);
    return db_.get();
}

RadioState PresetStore::load(std::string& warning) const {
    warning.clear();
    RadioState state;
    std::lock_guard<std::mutex> lock(mutex_);
    cdp::UserDb* db = database(warning);
    if (!db) {
        return state;
    }
    const auto number = [&](const char* key, bool& found) {
        const std::string text = valueOf(*db, key);
        found = !text.empty();
        return found ? std::atoi(text.c_str()) : 0;
    };
    bool found = false;
    const int volume = number("volume", found);
    if (found) {
        state.volume = std::clamp(volume, 0, 100);
    }
    const int muted = number("muted", found);
    if (found) {
        state.muted = muted != 0;
    }
    const int resume = number("auto_resume", found);
    if (found) {
        state.autoResume = resume != 0;
    }
    const std::string country = valueOf(*db, "active_country");
    if (isCountryCode(country)) {
        state.activeCountry = country;
    }
    {
        cdp::SqlStatement st(db->handle(), std::string("SELECT p.slot, ") + kStationColumns +
                                               " FROM radio_presets p JOIN radio_stations s ON s.uuid = p.uuid");
        while (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            const int slot = static_cast<int>(st.integer());
            const Station s = readStation(st);
            if (slot >= 0 && slot < kPresets && s.valid()) {
                state.presets[static_cast<size_t>(slot)] = s;
            }
        }
    }
    {
        cdp::SqlStatement st(db->handle(), std::string("SELECT ") + kStationColumns +
                                               " FROM radio_stations s WHERE s.uuid = "
                                               "(SELECT value FROM radio_state WHERE key='last_station')");
        if (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            const Station s = readStation(st);
            if (s.valid()) {
                state.lastStation = s;
            }
        }
    }
    return state;
}

bool PresetStore::save(const RadioState& state) const {
    std::string warning;
    std::lock_guard<std::mutex> lock(mutex_);
    cdp::UserDb* db = database(warning);
    return db && writeState(*db, state);
}

} // namespace webradio
