// AAC par le décodeur de Windows (Media Foundation, CLSID_CMSAACDecMFT). Les
// fonctions de mfplat.dll sont chargées à l'exécution : le programme démarre
// aussi sur un Windows « N » sans Media Feature Pack
#include "aac_decoder.h"
#include "dynamic_library.h"

#include <initguid.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wmcodecdsp.h>

#include <cstring>

namespace cdpaac {

namespace {

struct Platform {
    DynamicLibrary library;
    decltype(&::MFStartup) startup{};
    decltype(&::MFShutdown) shutdown{};
    decltype(&::MFCreateMediaType) createMediaType{};
    decltype(&::MFCreateSample) createSample{};
    decltype(&::MFCreateMemoryBuffer) createBuffer{};
    bool available{false};

    Platform() {
        available = library.open("mfplat.dll") && library.resolve(startup, "MFStartup") &&
                    library.resolve(shutdown, "MFShutdown") &&
                    library.resolve(createMediaType, "MFCreateMediaType") &&
                    library.resolve(createSample, "MFCreateSample") &&
                    library.resolve(createBuffer, "MFCreateMemoryBuffer");
    }
};

Platform& platform() {
    static Platform instance;
    return instance;
}

template <typename T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    T* get() const { return pointer_; }
    T* operator->() const { return pointer_; }
    T** put() {
        reset();
        return &pointer_;
    }
    explicit operator bool() const { return pointer_ != nullptr; }
    void reset() {
        if (pointer_) {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

private:
    T* pointer_{nullptr};
};

class MediaFoundationAac : public IAacDecoder {
public:
    ~MediaFoundationAac() override { close(); }

    std::string name() const override { return "mediafoundation"; }

    AacProbe probe() override {
        if (!platform().available) {
            return {false, 0, "Media Foundation absent (Windows « N » sans Media Feature Pack)"};
        }
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HRESULT result;
        {
            Com<IMFTransform> transform;
            result = CoCreateInstance(CLSID_CMSAACDecMFT, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(transform.put()));
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        if (FAILED(result)) {
            return {false, 0, "décodeur AAC de Windows absent"};
        }
        return {true, kAacLc | kHeAac | kHeAacV2, "décodeur AAC de Windows (Media Foundation)"};
    }

    bool open(const AacConfig& config, std::string& error) override {
        close();
        config_ = config;
        if (!platform().available) {
            error = "Media Foundation absent";
            return false;
        }
        comOwned_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        started_ = SUCCEEDED(platform().startup(MF_VERSION, MFSTARTUP_LITE));
        if (!started_ || FAILED(CoCreateInstance(CLSID_CMSAACDecMFT, nullptr, CLSCTX_INPROC_SERVER,
                                                 IID_PPV_ARGS(transform_.put())))) {
            error = "décodeur AAC de Windows indisponible";
            close();
            return false;
        }
        // Les types sont fixés à la première trame, qui donne fréquence et canaux
        return true;
    }

    bool decode(const uint8_t* data, size_t size, PcmBlock& out) override {
        out.clear();
        if (!transform_) {
            return false;
        }
        // Les trames brutes sont présentées au format ADTS
        std::vector<uint8_t> framed;
        if (config_.framing == AacFraming::Raw) {
            if (!adtsFromRaw(config_.extradata, data, size, framed)) {
                return false;
            }
            data = framed.data();
            size = framed.size();
        }
        if (!configured_ && !configure(data, size)) {
            return false;
        }

        Com<IMFMediaBuffer> buffer;
        Com<IMFSample> sample;
        BYTE* memory = nullptr;
        if (FAILED(platform().createBuffer(static_cast<DWORD>(size), buffer.put())) ||
            FAILED(buffer->Lock(&memory, nullptr, nullptr))) {
            return false;
        }
        std::memcpy(memory, data, size);
        buffer->Unlock();
        buffer->SetCurrentLength(static_cast<DWORD>(size));
        if (FAILED(platform().createSample(sample.put())) ||
            FAILED(sample->AddBuffer(buffer.get()))) {
            return false;
        }
        HRESULT result = transform_->ProcessInput(0, sample.get(), 0);
        if (result == MF_E_NOTACCEPTING) {
            if (!drainOutput(out)) {
                return false;
            }
            result = transform_->ProcessInput(0, sample.get(), 0);
        }
        return SUCCEEDED(result) && drainOutput(out);
    }

    bool drain(PcmBlock& out) override {
        out.clear();
        if (!transform_) {
            return false;
        }
        if (!configured_) {
            return true;   // aucune trame reçue
        }
        transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        return SUCCEEDED(transform_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0)) &&
               drainOutput(out);
    }

    void flush() override {
        if (transform_) {
            transform_->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
        }
    }

    void close() override {
        transform_.reset();
        configured_ = false;
        if (started_) {
            platform().shutdown();
            started_ = false;
        }
        if (comOwned_) {
            CoUninitialize();
            comOwned_ = false;
        }
    }

private:
    bool configure(const uint8_t* data, size_t size) {
        int rate = config_.sampleRate;
        int channels = config_.channels;
        const bool latm = config_.framing == AacFraming::Latm;
        if (!latm && !parseAdtsHeader(data, size, rate, channels)) {
            return false;
        }
        Com<IMFMediaType> input;
        if (FAILED(platform().createMediaType(input.put()))) {
            return false;
        }
        // HEAACWAVEINFO sans sa partie WAVEFORMATEX : type de charge (1 : ADTS,
        // 3 : LOAS), profil non précisé, puis champs réservés
        UINT8 userData[12] = {};
        userData[0] = latm ? 3 : 1;
        userData[2] = 0xFE;
        input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        input->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, latm ? 3 : 1);
        input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(rate));
        input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels));
        input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        input->SetBlob(MF_MT_USER_DATA, userData, sizeof(userData));
        if (FAILED(transform_->SetInputType(0, input.get(), 0)) || !selectOutput()) {
            return false;
        }
        transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
        configured_ = true;
        return true;
    }

    // Sortie en flottants
    bool selectOutput() {
        for (DWORD index = 0;; ++index) {
            Com<IMFMediaType> type;
            if (FAILED(transform_->GetOutputAvailableType(0, index, type.put()))) {
                return false;
            }
            GUID subtype{};
            type->GetGUID(MF_MT_SUBTYPE, &subtype);
            if (subtype != MFAudioFormat_Float) {
                continue;
            }
            UINT32 rate = 0, channels = 0;
            type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
            type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
            if (rate == 0 || channels == 0 || FAILED(transform_->SetOutputType(0, type.get(), 0))) {
                return false;
            }
            rate_ = static_cast<int>(rate);
            channels_ = static_cast<int>(channels);
            return true;
        }
    }

    bool drainOutput(PcmBlock& out) {
        for (int guard = 0; guard < 64; ++guard) {
            MFT_OUTPUT_STREAM_INFO info{};
            if (FAILED(transform_->GetOutputStreamInfo(0, &info))) {
                return false;
            }
            Com<IMFSample> sample;
            Com<IMFMediaBuffer> buffer;
            const bool provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                                                   MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
            if (!provides &&
                (FAILED(platform().createSample(sample.put())) ||
                 FAILED(platform().createBuffer(info.cbSize ? info.cbSize : 65536,
                                                buffer.put())) ||
                 FAILED(sample->AddBuffer(buffer.get())))) {
                return false;
            }
            MFT_OUTPUT_DATA_BUFFER output{};
            output.pSample = sample.get();
            DWORD status = 0;
            const HRESULT result = transform_->ProcessOutput(0, 1, &output, &status);
            if (output.pEvents) {
                output.pEvents->Release();
            }
            Com<IMFSample> supplied;
            if (provides && output.pSample) {
                *supplied.put() = output.pSample;
            }
            if (result == MF_E_TRANSFORM_NEED_MORE_INPUT) {
                return true;
            }
            if (result == MF_E_TRANSFORM_STREAM_CHANGE) {
                // HE-AAC : la fréquence réelle apparaît après les premières trames
                if (!selectOutput()) {
                    return false;
                }
                continue;
            }
            IMFSample* produced = provides ? supplied.get() : sample.get();
            if (FAILED(result) || !produced || !append(produced, out)) {
                return false;
            }
        }
        return true;
    }

    bool append(IMFSample* sample, PcmBlock& out) {
        Com<IMFMediaBuffer> contiguous;
        BYTE* memory = nullptr;
        DWORD bytes = 0;
        if (FAILED(sample->ConvertToContiguousBuffer(contiguous.put())) ||
            FAILED(contiguous->Lock(&memory, nullptr, &bytes))) {
            return false;
        }
        const float* values = reinterpret_cast<const float*>(memory);
        out.samples.insert(out.samples.end(), values, values + bytes / sizeof(float));
        out.sampleRate = rate_;
        out.channels = channels_;
        contiguous->Unlock();
        return true;
    }

    AacConfig config_;
    Com<IMFTransform> transform_;
    bool configured_{false};
    bool started_{false};
    bool comOwned_{false};
    int rate_{0};
    int channels_{0};
};

} // namespace

std::unique_ptr<IAacDecoder> makeMediaFoundationAac() {
    return std::make_unique<MediaFoundationAac>();
}

} // namespace cdpaac
