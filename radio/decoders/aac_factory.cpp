#include "aac_decoder.h"

#include "core/platform.h"

namespace webradio {

std::vector<std::string> defaultAacOrder() {
#if CDP_OS_WINDOWS
    return {"mediafoundation", "ffmpeg"};
#else
    return {"ffmpeg", "fdk", "gstreamer"};
#endif
}

std::unique_ptr<IAacDecoder> makeAacDecoder(const std::string& name, const AacOptions& options) {
    if (name == "ffmpeg") {
        return makeLibavAac(name, "aac", options);
    }
#if CDP_OS_WINDOWS
    if (name == "mediafoundation") {
        return makeMediaFoundationAac();
    }
#else
    if (name == "fdk") {
        return makeLibavAac(name, "libfdk_aac", options);
    }
    if (name == "gstreamer") {
        return makeGstreamerAac();
    }
#endif
    return nullptr;
}

} // namespace webradio
