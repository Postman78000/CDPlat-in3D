// Le FFmpeg fourni avec le programme (Windows) ne contient aucun décodeur ni
// encodeur AAC (règle 8). Lancé aussi avant chaque publication
#include "test_check.h"

extern "C" {
#include <libavcodec/avcodec.h>
}

#include <cstdio>
#include <cstring>
#include <initializer_list>

int main() {
    std::printf("avcodec %u, configuration : %s\n", avcodec_version() >> 16,
                avcodec_configuration());
    for (const AVCodecID id : {AV_CODEC_ID_AAC, AV_CODEC_ID_AAC_LATM}) {
        CHECK(avcodec_find_decoder(id) == nullptr);
        CHECK(avcodec_find_encoder(id) == nullptr);
    }
    // Aucun codec dont le nom évoque l'AAC, quel que soit son identifiant
    void* position = nullptr;
    int codecs = 0;
    while (const AVCodec* codec = av_codec_iterate(&position)) {
        ++codecs;
        std::printf("  %s %s\n", av_codec_is_decoder(codec) ? "decodeur" : "encodeur",
                    codec->name);
        CHECK(std::strstr(codec->name, "aac") == nullptr);
        CHECK(!av_codec_is_encoder(codec));
    }
    CHECK(codecs > 0);
    // Les formats libres sont là
    for (const AVCodecID id :
         {AV_CODEC_ID_MP3, AV_CODEC_ID_FLAC, AV_CODEC_ID_OPUS, AV_CODEC_ID_VORBIS}) {
        CHECK(avcodec_find_decoder(id) != nullptr);
    }
    return TEST_RESULT();
}
