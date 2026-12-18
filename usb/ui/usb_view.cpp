#include "usb_view.h"

#include <cstdio>

namespace cdpusb {

std::string formatClock(double seconds) {
    const long total = seconds > 0 ? static_cast<long>(seconds) : 0;
    char text[32];
    if (total >= 3600) {
        std::snprintf(text, sizeof(text), "%ld:%02ld:%02ld", total / 3600, (total / 60) % 60,
                      total % 60);
    } else {
        std::snprintf(text, sizeof(text), "%ld:%02ld", total / 60, total % 60);
    }
    return text;
}

nlohmann::json UsbView::toJson() const {
    using nlohmann::json;
    json out;
    out["power"] = power;
    out["screen"] = static_cast<int>(screen);
    out["led"] = static_cast<int>(led);
    out["hasKey"] = hasKey;
    out["keyId"] = keyId;
    out["keyName"] = keyName;
    out["keyKind"] = static_cast<int>(keyKind);
    out["keyOnline"] = keyOnline;
    out["scanning"] = scanning;
    out["trackCount"] = trackCount;
    out["albumCount"] = albumCount;
    out["totalSeconds"] = totalSeconds;
    out["scopeArtist"] = scopeArtist;
    out["paused"] = paused;
    out["number"] = number;
    out["total"] = total;
    out["position"] = position;
    out["duration"] = duration;
    out["artist"] = artist;
    out["title"] = title;
    out["album"] = album;
    out["format"] = format;
    out["shuffle"] = shuffle;
    out["repeat"] = repeat;
    out["replayGain"] = replayGain;
    json next = json::array();
    for (const UpcomingView& u : upcoming) {
        next.push_back({{"number", u.number}, {"title", u.title}, {"duration", u.duration},
                        {"current", u.current}});
    }
    out["upcoming"] = next;
    out["queueScroll"] = queueScroll;
    out["resumeTitle"] = resumeTitle;
    out["resumePosition"] = resumePosition;
    out["navLevel"] = navLevel;
    out["navEntries"] = navEntries;
    out["navSelected"] = navSelected;
    out["navPosition"] = navPosition;
    out["navCount"] = navCount;
    out["navTyped"] = navTyped;
    out["sourceSelected"] = sourceSelected;
    json sourceList = json::array();
    for (const SourceEntryView& s : sources) {
        sourceList.push_back({{"label", s.label}, {"kind", static_cast<int>(s.kind)},
                              {"online", s.online}, {"add", s.add}});
    }
    out["sources"] = sourceList;
    out["btEntries"] = btEntries;
    out["btSelected"] = btSelected;
    out["btLoading"] = btLoading;
    out["menuEntries"] = menuEntries;
    out["menuSelected"] = menuSelected;
    out["menuKeyName"] = menuKeyName;
    out["renameText"] = renameText;
    out["contactText"] = contactText;
    out["contactRefused"] = contactRefused;
    out["helpLines"] = helpLines;
    out["helpNotice"] = helpNotice;
    out["errorTitle"] = errorTitle;
    out["errorDetail"] = errorDetail;
    out["volume"] = volume;
    out["muted"] = muted;
    out["volumeShown"] = volumeShown;
    out["bluetooth"] = bluetooth;
    json buttonList = json::object();
    for (const auto& [name, b] : buttons) {
        buttonList[name] = {{"pressed", b.pressed}, {"on", b.on}, {"enabled", b.enabled}};
    }
    out["buttons"] = buttonList;
    out["spectrum"] = spectrum;
    out["coverRevision"] = coverRevision;
    json carouselItems = json::array();
    for (const CarouselItemView& item : carousel.items) {
        carouselItems.push_back({{"offset", item.offset}, {"albumKey", item.albumKey}, {"artist", item.artist},
                                 {"album", item.album}, {"art", item.art != nullptr},
                                 {"artRevision", item.artRevision}});
    }
    out["carousel"] = {{"open", carousel.open}, {"position", carousel.position}, {"count", carousel.count},
                       {"items", carouselItems}};
    out["coverJobsDone"] = coverJobsDone;
    out["coverJobsTotal"] = coverJobsTotal;
    return out;
}

} // namespace cdpusb
