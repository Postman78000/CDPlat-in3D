#pragma once

// Outils de texte UTF-8 de la bibliothèque : réparation des étiquettes (EF-ID-01),
// clés de comparaison et de tri sans casse ni accents (EF-ID-08, EF-COV-03)

#include <string>
#include <string_view>

namespace cdpusb {

// Longueur maximale d'un texte d'étiquette ou de nom, en octets (ENF-16)
constexpr size_t kMaxTextBytes = 512;

bool isValidUtf8(std::string_view text);

// Latin-1 → UTF-8
std::string latin1ToUtf8(std::string_view text);

// Réduit à `maxBytes` sans couper un caractère ; remplace les caractères de
// contrôle par une espace (ENF-16)
std::string limitText(std::string_view text, size_t maxBytes = kMaxTextBytes);

// Un texte lu comme du Latin-1 qui est en réalité de l'UTF-8 (« Ã© ») est
// rétabli en UTF-8 ; tout autre texte est rendu tel quel (EF-ID-01)
std::string repairLatin1Mojibake(const std::string& utf8);

// Retire les espaces de début et de fin
std::string trim(std::string_view text);

// Sans casse ni accents (table des lettres latines accentuées ; les autres
// écritures sont comparées par point de code, grec et cyrillique ramenés en
// minuscules) ; les marques combinantes sont retirées
std::string foldKey(std::string_view utf8);

// foldKey sans article initial « the », « le », « la », « les », « l' » (EF-ID-08)
std::string sortKey(std::string_view utf8);

// Comparaison « naturelle » : les suites de chiffres se comparent comme des
// nombres (2 avant 10). Négatif, nul ou positif
int naturalCompare(std::string_view a, std::string_view b);

} // namespace cdpusb
