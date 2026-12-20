#include "node.h"

#include "style/contrat/contract.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace cdpstyle {
namespace {

using nlohmann::json;
namespace fs = std::filesystem;

struct Loader {
    fs::path directory;
    Style& style;
    std::vector<std::string>& errors;
    json classes = json::object();
    json colors = json::object();
    std::string where{};

    void error(const std::string& message) { errors.push_back(where + " : " + message); }

    json read(const std::string& name) {
        where = name;
        std::ifstream in(directory / name, std::ios::binary);
        if (!in) {
            error("fichier absent");
            return json::object();
        }
        const json document = json::parse(in, nullptr, false);
        if (document.is_discarded()) {
            error("JSON invalide");
            return json::object();
        }
        return document;
    }

    Color color(const json& value) {
        std::string text = value.is_string() ? value.get<std::string>() : std::string();
        if (!text.empty() && text[0] == '@') {
            text = colors.value(text.substr(1), std::string());
        }
        if ((text.size() != 7 && text.size() != 9) || text[0] != '#' ||
            text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) {
            error("couleur invalide : " + value.dump());
            return {};
        }
        auto byte = [&text](size_t at) { return static_cast<uint8_t>(std::stoi(text.substr(at, 2), nullptr, 16)); };
        return {byte(1), byte(3), byte(5), text.size() == 9 ? byte(7) : uint8_t{255}};
    }

    Paint paint(const json& value) {
        if (!value.is_object()) {
            return Paint::solid(color(value));
        }
        std::vector<Stop> stops;
        for (const json& stop : value.value("arrets", json::array())) {
            stops.push_back({stop.at(0).get<float>(), color(stop.at(1))});
        }
        if (value.contains("radial")) {
            return Paint::radial(value["radial"].at(0).get<float>(), value["radial"].at(1).get<float>(),
                                 std::move(stops));
        }
        return Paint::linear(value.value("angle", 180.0f), std::move(stops));
    }

    // [x, y, flou, étalement, couleur, "interne"]
    std::vector<Shadow> shadows(const json& list) {
        std::vector<Shadow> result;
        for (const json& s : list) {
            result.push_back({s.at(0).get<float>(), s.at(1).get<float>(), s.at(2).get<float>(),
                              s.at(3).get<float>(), color(s.at(4)), s.size() > 5});
        }
        return result;
    }

    void checkCondition(const std::string& condition) {
        std::string field, value;
        bool negated = false;
        if (!condition.empty() && (!parseCondition(condition, field, value, negated) ||
                                   (!findField(field) && field != "pochette"))) {
            error("condition sur un champ inconnu : " + condition);
        }
    }

    void checkText(const std::string& text) {
        for (size_t open = text.find('{'); open != std::string::npos; open = text.find('{', open + 1)) {
            const size_t close = text.find('}', open);
            if (close == std::string::npos ||
                !findField(text.substr(open + 1, text.find_first_of(":}", open) - open - 1))) {
                error("champ inconnu dans le texte : " + text);
                return;
            }
        }
    }

    // `inherited` : police, corps et couleur du parent, comme en CSS
    Node node(json source, const Node& inherited) {
        // Les classes sont appliquées d'abord, les champs de l'élément l'emportent
        if (source.contains("classe")) {
            const std::string name = source["classe"].get<std::string>();
            if (!classes.contains(name)) {
                error("classe inconnue : " + name);
            } else {
                json merged = classes[name];
                merged.update(source);
                source = std::move(merged);
            }
        }
        static const std::map<std::string, NodeType> types = {
            {"rangee", NodeType::Row},      {"colonne", NodeType::Column},  {"pile", NodeType::Stack},
            {"boite", NodeType::Box},       {"texte", NodeType::Text},      {"icone", NodeType::Icon},
            {"pochette", NodeType::Cover},  {"spectre", NodeType::Spectrum},{"progression", NodeType::Progress},
            {"curseur", NodeType::Slider},  {"liste", NodeType::List},    {"aiguille", NodeType::Needle},
            {"cadran", NodeType::Dial},     {"oeil", NodeType::Eye},
            {"gradins", NodeType::Steps},
            {"ampoules", NodeType::Bulbs},
            {"ondes", NodeType::Ripples}};
        Node n;
        const std::string type = source.value("type", "boite");
        if (const auto found = types.find(type); found != types.end()) {
            n.type = found->second;
        } else {
            error("type inconnu : " + type);
        }
        n.width = source.value("l", -1.0f);
        n.height = source.value("h", -1.0f);
        n.flex = source.value("flex", 0.0f);
        n.extra = source.value("extra", 0.0f);
        n.gap = source.value("ecart", 0.0f);
        if (source.contains("marge")) {
            const json& m = source["marge"];
            for (size_t i = 0; i < 4; ++i) {
                n.pad[i] = m.is_array() ? m.at(i % m.size()).get<float>() : m.get<float>();
            }
        }
        n.justify = source.value("repartition", n.justify);
        n.align = source.value("alignement", n.align);
        if (source.contains("position")) {
            n.absolute = true;
            n.atX = source["position"].at(0).get<float>();
            n.atY = source["position"].at(1).get<float>();
        }
        n.radius = source.value("rayon", 0.0f);
        n.cut = source.value("coupe", 0.0f);
        n.skew = source.value("biais", 0.0f);
        n.ring = source.value("couronne", 0.0f);
        if (source.contains("bord")) {
            n.border = source["bord"].at(0).get<float>();
            n.borderColor = color(source["bord"].at(1));
        }
        if (source.contains("fond")) {
            n.hasFill = true;
            n.fill = paint(source["fond"]);
        }
        if (source.contains("fondActif")) {
            n.hasActiveFill = true;
            n.activeFill = paint(source["fondActif"]);
        }
        n.shadows = shadows(source.value("ombres", json::array()));
        if (source.contains("appuye")) {
            n.pressedOffset = source["appuye"].value("decalage", 0.0f);
            n.pressedShadows = shadows(source["appuye"].value("ombres", json::array()));
        }
        if (source.contains("trame")) {
            n.stripes = source["trame"].at(0).get<float>();
            n.stripePeriod = source["trame"].at(1).get<float>();
            n.stripeColor = color(source["trame"].at(2));
            n.stripesCrossed = source["trame"].size() > 3 && source["trame"].at(3) == "croisee";
        }
        n.text = source.value("texte", "");
        checkText(n.text);
        n.font = source.value("police", inherited.font);
        n.size = source.value("corps", inherited.size);
        n.spacing = source.value("espacement", inherited.spacing);
        n.line = source.value("interligne", inherited.line);
        n.color = source.contains("couleur") ? color(source["couleur"]) : inherited.color;
        n.hasActiveColor = source.contains("couleurActive") || inherited.hasActiveColor;
        n.activeColor = source.contains("couleurActive") ? color(source["couleurActive"]) : inherited.activeColor;
        n.textAlign = source.value("aligne", n.textAlign);
        if (n.type == NodeType::Text && !style.fonts.count(n.font)) {
            error("police inconnue : " + n.font);
        }
        n.command = source.value("commande", "");
        if (!n.command.empty() && !isKnownCommand(n.command)) {
            error("commande inconnue : " + n.command);
        }
        n.value = source.value("valeur", 0);
        n.condition = source.value("si", "");
        n.activeCondition = source.value("actifSi", "");
        checkCondition(n.condition);
        checkCondition(n.activeCondition);
        n.path = source.value("trace", "");
        if (source.contains("vue")) {
            n.viewW = source["vue"].at(0).get<float>();
            n.viewH = source["vue"].at(1).get<float>();
        }
        n.strokeWidth = source.value("trait", 0.0f);
        n.filled = source.value("plein", true);
        n.count = source.value("nombre", 0);
        if (source.contains("segments")) {
            n.segment = source["segments"].at(0).get<float>();
            n.segmentPeriod = source["segments"].at(1).get<float>();
        }
        for (const json& step : source.value("paliers", json::array())) {
            n.steps.emplace_back(step.at(0).get<float>(), color(step.at(1)));
        }
        n.items = source.value("elements", "liste");
        n.skipCurrent = source.value("apresCourant", false);
        n.columns = source.value("colonnes", 0);
        n.matrix = source.value("matrice", false);
        n.display = source.value("afficheur", false);
        n.backdrop = source.contains("fondPochette");
        if (n.backdrop) {
            n.veil = color(source["fondPochette"]);
        }
        n.coverHidden = source.value("vignette", false);
        n.spectrumFrame = source.value("cadreSpectre", false);
        n.dimColor = source.contains("couleurSecondaire") ? color(source["couleurSecondaire"]) : n.color;
        n.labels = source.value("libelles", false);
        n.tint = source.value("teinte", false);
        n.capitals = source.value("majuscules", false);
        for (const json& entry : source.value("teintes", json::array())) {
            n.palette.push_back(color(entry));
        }
        if (n.tint && (!n.hasFill || n.fill.stops.empty())) {
            error("teinte sans dégradé");
        }
        if (n.type == NodeType::Progress && source.contains("champ")) {
            n.field = source.value("champ", "");
            if (!findField(n.field)) {
                error("champ inconnu : " + n.field);
            }
            for (const json& mark : source.at("echelle")) {
                n.scale.emplace_back(mark.at(0).get<float>(), mark.at(1).get<float>());
            }
            if (n.scale.size() != 2 || n.scale[0].first >= n.scale[1].first) {
                error("échelle de niveau invalide");
            }
        }
        n.rowPitch = source.value("rangee", 0.0f);
        if (n.type == NodeType::Needle) {
            n.field = source.value("champ", "");
            if (!findField(n.field)) {
                error("champ inconnu : " + n.field);
            }
            n.pivotX = source.at("pivot").at(0).get<float>();
            n.pivotY = source.at("pivot").at(1).get<float>();
            n.inner = source.value("depart", 0.0f);
            n.reach = source.at("longueur").get<float>();
            for (const json& mark : source.at("echelle")) {
                n.scale.emplace_back(mark.at(0).get<float>(), mark.at(1).get<float>());
            }
            if (n.scale.size() < 2) {
                error("échelle d'aiguille trop courte");
            }
            if (source.contains("temoin")) {
                const json& peak = source["temoin"];
                n.hasPeak = true;
                n.peak = peak.value("seuil", 0.0f);
                n.peakX = peak.at("position").at(0).get<float>();
                n.peakY = peak.at("position").at(1).get<float>();
                n.peakRadius = peak.value("rayon", 4.0f);
                n.peakColor = color(peak.at("couleur"));
            }
        }
        for (const json& child : source.value("enfants", json::array())) {
            n.children.push_back(node(child, n));
        }
        return n;
    }

    void run() {
        const json manifest = read("style.json");
        if (!errors.empty()) {
            return;
        }
        if (manifest.value("contrat", 0) != kContractVersion) {
            error("version du contrat différente de " + std::to_string(kContractVersion));
            return;
        }
        style.id = manifest.value("id", "");
        classes = manifest.value("classes", json::object());
        colors = manifest.value("couleurs", json::object());
        style.texts = manifest.value("textes", style.texts);
        const json fonts = manifest.value("polices", json::object());
        for (const auto& item : fonts.items()) {
            std::ifstream in(directory / item.value().get<std::string>(), std::ios::binary);
            auto font = std::make_unique<Font>();
            if (!in || !font->load({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()})) {
                error("police illisible : " + item.key());
            }
            style.fonts[item.key()] = std::move(font);
        }
        if (!errors.empty()) {
            return;
        }
        const json window = manifest.value("fenetre", json::object());
        where = "fenetre";
        const auto apply = [&](const char* name, Color& target) {
            if (window.contains(name)) {
                target = color(window[name]);
            }
        };
        apply("voile", style.window.veil);
        apply("fond", style.window.panel);
        apply("touche", style.window.key);
        apply("texte", style.window.text);
        apply("doux", style.window.dim);
        apply("accent", style.window.accent);
        style.window.font = window.value("police", style.fonts.empty() ? std::string() : style.fonts.begin()->first);
        if (!style.fonts.count(style.window.font)) {
            error("police inconnue : " + style.window.font);
        }
        for (const bool portrait : {false, true}) {
            const json layout = read(portrait ? "portrait.json" : "paysage.json");
            if (!layout.contains("racine")) {
                error("« racine » absente");
                continue;
            }
            (portrait ? style.portraitW : style.landscapeW) = layout.value("largeur", 0.0f);
            (portrait ? style.portraitH : style.landscapeH) = layout.value("hauteur", 0.0f);
            (portrait ? style.portrait : style.landscape) = node(layout["racine"], Node{});
        }
    }
};

} // namespace

bool parseCondition(const std::string& condition, std::string& field, std::string& value, bool& negated) {
    negated = false;
    value.clear();
    const size_t equal = condition.find('=');
    if (equal != std::string::npos) {
        negated = equal > 0 && condition[equal - 1] == '!';
        field = condition.substr(0, equal - (negated ? 1 : 0));
        value = condition.substr(equal + 1);
    } else {
        negated = !condition.empty() && condition[0] == '!';
        field = condition.substr(negated ? 1 : 0);
    }
    return !field.empty();
}

bool loadStyle(const std::string& directory, Style& style, std::vector<std::string>& errors) {
    errors.clear();
    Loader loader{fs::u8path(directory), style, errors};
    try {
        loader.run();
    } catch (const json::exception& failure) {
        loader.error(failure.what());
    }
    return errors.empty();
}

} // namespace cdpstyle
