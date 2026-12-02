#pragma once

#include <string>

namespace cdp {

// SHA-1 en hexadécimal minuscule (40 caractères). Sert de clé d'index, sans usage de sécurité
std::string sha1Hex(const std::string& data);

} // namespace cdp
