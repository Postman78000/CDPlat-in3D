#pragma once

// Traitement des textes de l'annuaire et des flux (UTF-8)

#include <string>

namespace webradio {

std::string trim(const std::string& text);
bool isValidUtf8(const std::string& text);
std::string latin1ToUtf8(const std::string& text);
// Texte reçu d'un flux : UTF-8 s'il est valide, Latin-1 sinon (§3.4)
std::string toUtf8(const std::string& text);
// Minuscules sans accents (lettres latines), pour les comparaisons et les tris :
// « Équateur » -> « equateur ». Les autres caractères sont conservés
std::string foldForSort(const std::string& utf8);

// Métadonnées ICY : valeur de StreamTitle dans « StreamTitle='…';… », vide si
// absente. Le texte rendu est en UTF-8
std::string icyStreamTitle(const std::string& packet);
// « Artiste - Titre » découpé au premier « - » : affiché « Artiste – Titre »
std::string formatTitle(const std::string& streamTitle);

} // namespace webradio
