#include "aac_decoder.h"

#include "core/platform.h"

namespace cdpaac {

std::vector<std::string> defaultAacOrder() {
#if CDP_OS_WINDOWS
    return {"mediafoundation", "ffmpeg"};
#elif CDP_OS_ANDROID
    // Décodeur du système en tête (EF-AND-50) ; FFmpeg est livré sans AAC
    return {"mediacodec", "ffmpeg"};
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
#elif CDP_OS_ANDROID
    if (name == "mediacodec") {
        return makeMediaCodecAac();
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

} // namespace cdpaac
