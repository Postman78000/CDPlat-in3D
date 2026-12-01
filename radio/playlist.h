#pragma once

// Listes de lecture .pls et .m3u (les .m3u8 HLS sont lues par FFmpeg)

#include <string>

namespace webradio {

bool isWebUrl(const std::string& url);   // http:// ou https://
// true si l'adresse désigne une liste .pls ou .m3u à développer
bool isPlaylistUrl(const std::string& url);
// Première adresse http(s) de la liste ; vide si aucune
std::string firstPlaylistEntry(const std::string& content);

} // namespace webradio
