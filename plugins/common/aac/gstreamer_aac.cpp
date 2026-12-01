// AAC par GStreamer et un greffon installé (avdec_aac, faad ou fdkaacdec).
// Bibliothèques chargées à l'exécution ; aucun en-tête de développement n'est
// requis : seules les déclarations utiles de l'interface C stable sont reprises
#include "aac_decoder.h"
#include "dynamic_library.h"

#include <cstring>
#include <mutex>

namespace cdpaac {

namespace {

struct MapInfo {   // GstMapInfo
    void* memory;
    int flags;
    unsigned char* data;
    size_t size;
    size_t maxsize;
    void* userData[4];
    void* reserved[4];
};

constexpr int kMapRead = 1;
constexpr int kStatePlaying = 4;
constexpr int kStateNull = 1;
constexpr uint64_t kMillisecond = 1000000;

struct Api {
    DynamicLibrary core;
    DynamicLibrary app;
    DynamicLibrary object;

    int (*initCheck)(int*, char***, void**){};
    void* (*parseLaunch)(const char*, void**){};
    void* (*binGetByName)(void*, const char*){};
    int (*setState)(void*, int){};
    void* (*factoryFind)(const char*){};
    void (*objectUnref)(void*){};
    void* (*bufferAllocate)(void*, size_t, void*){};
    size_t (*bufferFill)(void*, size_t, const void*, size_t){};
    int (*bufferMap)(void*, MapInfo*, int){};
    void (*bufferUnmap)(void*, MapInfo*){};
    void* (*sampleGetBuffer)(void*){};
    void* (*sampleGetCaps)(void*){};
    void* (*capsGetStructure)(const void*, unsigned){};
    int (*structureGetInt)(const void*, const char*, int*){};
    void (*miniObjectUnref)(void*){};
    int (*appPushBuffer)(void*, void*){};
    int (*appEndOfStream)(void*){};
    void* (*appTryPullSample)(void*, uint64_t){};

    bool available{false};
    std::string detail;

    Api() {
        if (!core.open("libgstreamer-1.0.so.0") || !app.open("libgstapp-1.0.so.0")) {
            detail = "GStreamer introuvable";
            return;
        }
        const bool complete =
            core.resolve(initCheck, "gst_init_check") &&
            core.resolve(parseLaunch, "gst_parse_launch") &&
            core.resolve(binGetByName, "gst_bin_get_by_name") &&
            core.resolve(setState, "gst_element_set_state") &&
            core.resolve(factoryFind, "gst_element_factory_find") &&
            core.resolve(objectUnref, "gst_object_unref") &&
            core.resolve(bufferAllocate, "gst_buffer_new_allocate") &&
            core.resolve(bufferFill, "gst_buffer_fill") &&
            core.resolve(bufferMap, "gst_buffer_map") &&
            core.resolve(bufferUnmap, "gst_buffer_unmap") &&
            core.resolve(sampleGetBuffer, "gst_sample_get_buffer") &&
            core.resolve(sampleGetCaps, "gst_sample_get_caps") &&
            core.resolve(capsGetStructure, "gst_caps_get_structure") &&
            core.resolve(structureGetInt, "gst_structure_get_int") &&
            core.resolve(miniObjectUnref, "gst_mini_object_unref") &&
            app.resolve(appPushBuffer, "gst_app_src_push_buffer") &&
            app.resolve(appEndOfStream, "gst_app_src_end_of_stream") &&
            app.resolve(appTryPullSample, "gst_app_sink_try_pull_sample");
        if (!complete || !initCheck(nullptr, nullptr, nullptr)) {
            detail = "GStreamer inutilisable";
            return;
        }
        for (const char* element : {"appsrc", "aacparse", "audioconvert", "appsink"}) {
            if (!has(element)) {
                detail = std::string("greffon GStreamer absent : ") + element;
                return;
            }
        }
        for (const char* candidate : {"avdec_aac", "fdkaacdec", "faad"}) {
            if (has(candidate)) {
                decoder = candidate;
                available = true;
                detail = std::string("GStreamer, greffon ") + candidate;
                return;
            }
        }
        detail = "aucun greffon AAC GStreamer";
    }

    bool has(const char* element) const {
        void* factory = factoryFind(element);
        if (factory) {
            objectUnref(factory);
        }
        return factory != nullptr;
    }

    std::string decoder;
};

Api& api() {
    static Api instance;
    return instance;
}

class GstreamerAac : public IAacDecoder {
public:
    ~GstreamerAac() override { close(); }

    std::string name() const override { return "gstreamer"; }

    AacProbe probe() override {
        if (!api().available) {
            return {false, 0, api().detail};
        }
        return {true, kAacLc | kHeAac | kHeAacV2, api().detail};
    }

    bool open(const AacConfig& config, std::string& error) override {
        close();
        config_ = config;
        if (!api().available || config.framing == AacFraming::Latm) {
            error = "décodeur indisponible pour ce flux";
            return false;
        }
        const std::string description =
            "appsrc name=in format=time do-timestamp=true "
            "caps=audio/mpeg,mpegversion=(int)4,stream-format=(string)adts ! aacparse ! " +
            api().decoder +
            " ! audioconvert ! audio/x-raw,format=F32LE,layout=interleaved "
            "! appsink name=out sync=false";
        void* problem = nullptr;
        pipeline_ = api().parseLaunch(description.c_str(), &problem);
        if (pipeline_) {
            source_ = api().binGetByName(pipeline_, "in");
            sink_ = api().binGetByName(pipeline_, "out");
        }
        if (!pipeline_ || !source_ || !sink_ || api().setState(pipeline_, kStatePlaying) == 0) {
            error = "pipeline GStreamer impossible";
            close();
            return false;
        }
        return true;
    }

    bool decode(const uint8_t* data, size_t size, PcmBlock& out) override {
        out.clear();
        if (!pipeline_) {
            return false;
        }
        std::vector<uint8_t> framed;
        if (config_.framing == AacFraming::Raw) {
            if (!adtsFromRaw(config_.extradata, data, size, framed)) {
                return false;
            }
            data = framed.data();
            size = framed.size();
        }
        void* buffer = api().bufferAllocate(nullptr, size, nullptr);
        if (!buffer) {
            return false;
        }
        api().bufferFill(buffer, 0, data, size);
        if (api().appPushBuffer(source_, buffer) != 0) {   // GST_FLOW_OK
            return false;
        }
        // La sortie est asynchrone : tout ce qui est prêt est recueilli
        collect(2 * kMillisecond, out);
        return true;
    }

    bool drain(PcmBlock& out) override {
        out.clear();
        if (!pipeline_ || api().appEndOfStream(source_) != 0) {   // GST_FLOW_OK
            return false;
        }
        // Après la fin du flux, la lecture rend un échantillon nul sans attendre ;
        // le délai ne borne qu'un greffon bloqué
        collect(500 * kMillisecond, out);
        return true;
    }

    void collect(uint64_t wait, PcmBlock& out) {
        while (void* sample = api().appTryPullSample(sink_, wait)) {
            int rate = 0, channels = 0;
            if (void* caps = api().sampleGetCaps(sample)) {
                const void* structure = api().capsGetStructure(caps, 0);
                api().structureGetInt(structure, "rate", &rate);
                api().structureGetInt(structure, "channels", &channels);
            }
            MapInfo map{};
            void* decoded = api().sampleGetBuffer(sample);
            if (decoded && rate > 0 && channels > 0 && api().bufferMap(decoded, &map, kMapRead)) {
                const float* values = reinterpret_cast<const float*>(map.data);
                out.samples.insert(out.samples.end(), values, values + map.size / sizeof(float));
                out.sampleRate = rate;
                out.channels = channels;
                api().bufferUnmap(decoded, &map);
            }
            api().miniObjectUnref(sample);
        }
    }

    void flush() override {}

    void close() override {
        if (!api().available) {
            return;
        }
        if (pipeline_) {
            api().setState(pipeline_, kStateNull);
        }
        for (void** element : {&source_, &sink_, &pipeline_}) {
            if (*element) {
                api().objectUnref(*element);
                *element = nullptr;
            }
        }
    }

private:
    AacConfig config_;
    void* pipeline_{nullptr};
    void* source_{nullptr};
    void* sink_{nullptr};
};

} // namespace

std::unique_ptr<IAacDecoder> makeGstreamerAac() { return std::make_unique<GstreamerAac>(); }

} // namespace cdpaac
