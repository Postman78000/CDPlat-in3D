#pragma once

// Lecture des étiquettes avec TagLib (EF-ID-01). Le contenu d'une clé n'est pas
// fiable (ENF-16) : toute erreur donne « pas d'étiquettes », les textes sont
// bornés et les images intégrées ne sont jamais lues

#include "metadata.h"

#include <filesystem>

namespace cdpusb {

// false : TagLib ne reconnaît pas le fichier ou ne peut pas le lire ; `out` est
// alors vide. La durée vient des propriétés audio du fichier
bool readTags(const std::filesystem::path& file, RawTags& out);

} // namespace cdpusb
