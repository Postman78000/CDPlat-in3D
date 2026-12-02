#include "tag_reader.h"

#include "text.h"

#include <taglib/audioproperties.h>
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>
#include <taglib/tstringlist.h>

#include <cctype>
#include <cstdlib>

namespace cdpusb {

namespace {

std::string clean(const TagLib::String& text) {
    return trim(limitText(repairLatin1Mojibake(text.to8Bit(true))));
}

std::string property(const TagLib::PropertyMap& props, const char* key) {
    const auto found = props.find(key);
    if (found == props.end() || found->second.isEmpty()) {
        return std::string();
    }
    return clean(found->second.front());
}

// « 3 », « 3/12 » → 3 ; sinon 0
int leadingNumber(const std::string& text) {
    size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) {
        ++i;
    }
    long value = 0;
    int digits = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) && digits < 5) {
        value = value * 10 + (text[i] - '0');
        ++i;
        ++digits;
    }
    return digits > 0 ? static_cast<int>(value) : 0;
}

int yearOf(const std::string& date) {
    const int year = leadingNumber(date);
    return (year >= 1000 && year <= 2999) ? year : 0;
}

} // namespace

bool readTags(const std::filesystem::path& file, RawTags& out) {
    out = RawTags();
    try {
        const TagLib::FileRef ref(file.c_str(), true, TagLib::AudioProperties::Fast);
        if (ref.isNull()) {
            return false;
        }
        if (const TagLib::AudioProperties* audio = ref.audioProperties()) {
            const int ms = audio->lengthInMilliseconds();
            out.duration = ms > 0 ? ms / 1000.0 : 0.0;
        }
        const TagLib::Tag* tag = ref.tag();
        if (!tag) {
            return true;
        }
        out.title = clean(tag->title());
        out.artist = clean(tag->artist());
        out.album = clean(tag->album());
        out.genre = clean(tag->genre());
        const TagLib::PropertyMap props = ref.properties();
        out.albumArtist = property(props, "ALBUMARTIST");
        out.track = leadingNumber(property(props, "TRACKNUMBER"));
        if (out.track == 0) {
            out.track = static_cast<int>(tag->track() > 0 && tag->track() < 100000 ? tag->track() : 0);
        }
        out.disc = leadingNumber(property(props, "DISCNUMBER"));
        out.year = yearOf(property(props, "DATE"));
        if (out.year == 0) {
            out.year = yearOf(std::to_string(tag->year()));
        }
        return true;
    } catch (...) {
        out = RawTags();
        return false;
    }
}

} // namespace cdpusb
