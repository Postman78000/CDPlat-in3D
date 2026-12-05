#include "formats.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace cdpusb {

bool isSupportedAudioFile(const std::filesystem::path& file) {
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const char* const kExtensions[] = {".mp3", ".flac", ".m4a", ".m4b", ".mp4", ".aac",
                                              ".ogg", ".oga", ".opus", ".wav", ".aif", ".aiff",
                                              ".aifc", ".wv", ".ape"};
    return std::any_of(std::begin(kExtensions), std::end(kExtensions),
                       [&](const char* e) { return extension == e; });
}

} // namespace cdpusb
