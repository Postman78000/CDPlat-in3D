#include "aac_decoder.h"

#include "core/platform.h"

namespace cdpaac {

std::vector<std::string> defaultAacOrder() {
#if CDP_OS_WINDOWS
    return {"mediafoundation", "ffmpeg"};
#elif CDP_OS_ANDROID
    // MediaCodec viendra en tête au jalon A2 (EF-AND-50)
    return {"ffmpeg"};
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
#elif !CDP_OS_ANDROID
    if (name == "fdk") {
        return makeLibavAac(name, "libfdk_aac", options);
    }
    if (name == "gstreamer") {
        return makeGstreamerAac();
    }
#endif
    return nullptr;
}

} // namespace cdpaac
