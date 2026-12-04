#pragma once

// Lecture stricte des champs d'un objet JSON d'interface (EF-JSON-06, EF-JSON-13) : chaque champ
// est obligatoire, typé et borné ; une erreur par champ, au format « fichier : /chemin = valeur ;
// attendu : … », toutes rapportées d'un coup.

#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace cdpack {

class Fields {
public:
    Fields(const nlohmann::json& object, std::string file, std::string pointer,
           std::vector<std::string>& errors)
        : object_(object), file_(std::move(file)), pointer_(std::move(pointer)), errors_(errors) {
        if (!object.is_object()) {
            valid_ = false;
            fail("", "un objet");
        }
    }

    // Sous-objet obligatoire
    Fields child(const char* key) const {
        static const nlohmann::json empty = nlohmann::json::object();
        const nlohmann::json* value = find(key);
        if (value && !value->is_object()) {
            fail(key, "un objet");
        } else if (!value) {
            fail(key, "un objet (champ absent)");
        }
        return Fields(value && value->is_object() ? *value : empty, file_, pointer_ + "/" + key,
                      errors_, value && value->is_object());
    }

    bool num(const char* key, float& out, float low = -1.0e9f, float high = 1.0e9f) const {
        const nlohmann::json* value = find(key);
        if (!value || !value->is_number()) {
            fail(key, "un nombre" + range(low, high), value);
            return false;
        }
        const float number = value->get<float>();
        if (number < low || number > high) {
            fail(key, "un nombre" + range(low, high), value);
            return false;
        }
        out = number;
        return true;
    }

    bool integer(const char* key, int& out, int low = -1000000, int high = 1000000) const {
        const nlohmann::json* value = find(key);
        if (!value || !value->is_number_integer() || value->get<int>() < low || value->get<int>() > high) {
            fail(key, "un entier de " + std::to_string(low) + " à " + std::to_string(high), value);
            return false;
        }
        out = value->get<int>();
        return true;
    }

    bool flag(const char* key, bool& out) const {
        const nlohmann::json* value = find(key);
        if (!value || !value->is_boolean()) {
            fail(key, "vrai ou faux", value);
            return false;
        }
        out = value->get<bool>();
        return true;
    }

    bool text(const char* key, std::string& out) const {
        const nlohmann::json* value = find(key);
        if (!value || !value->is_string()) {
            fail(key, "un texte", value);
            return false;
        }
        out = value->get<std::string>();
        return true;
    }

    // Couleur « #rrggbb »
    bool color(const char* key, uint8_t (&rgb)[3]) const {
        const nlohmann::json* value = find(key);
        const std::string s = value && value->is_string() ? value->get<std::string>() : "";
        bool valid = s.size() == 7 && s[0] == '#';
        for (size_t i = 1; valid && i < 7; ++i) {
            valid = std::isxdigit(static_cast<unsigned char>(s[i])) != 0;
        }
        if (!valid) {
            fail(key, "une couleur #rrggbb", value);
            return false;
        }
        for (int c = 0; c < 3; ++c) {
            rgb[c] = static_cast<uint8_t>(std::stoi(s.substr(1 + 2 * c, 2), nullptr, 16));
        }
        return true;
    }

    // Tableau de nombres de longueur fixe
    bool numbers(const char* key, float* out, size_t count) const {
        const nlohmann::json* value = find(key);
        bool valid = value && value->is_array() && value->size() == count;
        for (size_t i = 0; valid && i < count; ++i) {
            valid = (*value)[i].is_number();
        }
        if (!valid) {
            fail(key, std::to_string(count) + " nombres", value);
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            out[i] = (*value)[i].get<float>();
        }
        return true;
    }

    bool valid() const { return valid_; }
    const nlohmann::json& json() const { return object_; }

private:
    Fields(const nlohmann::json& object, std::string file, std::string pointer,
           std::vector<std::string>& errors, bool valid)
        : object_(object), file_(std::move(file)), pointer_(std::move(pointer)), errors_(errors), valid_(valid) {}

    const nlohmann::json* find(const char* key) const {
        const auto it = object_.find(key);
        return it == object_.end() ? nullptr : &*it;
    }
    static std::string range(float low, float high) {
        if (low <= -1.0e8f && high >= 1.0e8f) {
            return "";
        }
        const auto fmt = [](float v) {
            std::string s = std::to_string(v);
            s.erase(s.find_last_not_of('0') + 1);
            if (!s.empty() && s.back() == '.') {
                s.pop_back();
            }
            return s;
        };
        return " de " + fmt(low) + " à " + fmt(high);
    }
    void fail(const char* key, const std::string& expected, const nlohmann::json* value = nullptr) const {
        std::string where = pointer_ + (key[0] ? std::string("/") + key : std::string());
        std::string line = file_ + " : " + (where.empty() ? "/" : where);
        if (value) {
            std::string shown = value->dump();
            if (shown.size() > 60) {
                shown = shown.substr(0, 57) + "...";
            }
            line += " = " + shown;
        }
        errors_.push_back(line + " ; attendu : " + expected);
    }

    const nlohmann::json& object_;
    std::string file_;
    std::string pointer_;
    std::vector<std::string>& errors_;
    bool valid_{true};
};

} // namespace cdpack
