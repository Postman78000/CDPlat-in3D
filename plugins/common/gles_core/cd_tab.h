#pragma once

// Mises en page portrait du tuner et du lecteur USB avec trois onglets (USB, tuner, CD). Partagée par
// l'outil d'export des images 2D et par l'interface 2D, qui doivent lire la même mise en page.

#include <nlohmann/json.hpp>

#include <string>

namespace cdp3d {

// Les mises en page portrait de l'application (téléphone, 460 x 1000) n'ont que deux onglets, USB et
// RADIO, car l'application Android n'a pas de lecteur de CD. L'interface framebuffer a les trois
// appareils : l'outil les passe à trois onglets de même largeur (le CD à droite) pour que la touche CD
// existe aussi en portrait.
inline nlohmann::json withCdTab(const std::string& source, bool radio, int facade) {
    nlohmann::json root = nlohmann::json::parse(source, nullptr, false);
    if (!root.is_object()) {
        return root;
    }
    const auto retab = [](nlohmann::json& usb, nlohmann::json& other, nlohmann::json& cd) {
        usb["rect"] = {12, 18, 120, 52};
        other["rect"] = {140, 18, 120, 52};
        cd = other;
        cd["rect"] = {268, 18, 120, 52};
    };
    if (radio) {
        nlohmann::json& elements = root["facades"][std::to_string(facade)]["elements"];
        if (elements.contains("usb") && elements.contains("radio") && !elements.contains("cd")) {
            nlohmann::json cd;
            retab(elements["usb"], elements["radio"], cd);
            cd["commande"] = "cd";
            cd["texte"] = "@commun.legende.cd";
            elements["cd"] = cd;
        }
    } else if (root.contains("elements") && root["elements"].is_array()) {
        nlohmann::json* usb = nullptr;
        nlohmann::json* other = nullptr;
        bool hasCd = false;
        for (nlohmann::json& e : root["elements"]) {
            const std::string command = e.value("commande", "");
            if (command == "source") usb = &e;
            if (command == "switch:radio") other = &e;
            if (command == "switch:cd") hasCd = true;
        }
        if (usb && other && !hasCd) {
            nlohmann::json cd;
            retab(*usb, *other, cd);
            cd["id"] = "bascule-cd";
            cd["commande"] = "switch:cd";
            cd["texte"] = "@commun.legende.cd";
            root["elements"].push_back(cd);
        }
    }
    return root;
}

} // namespace cdp3d
