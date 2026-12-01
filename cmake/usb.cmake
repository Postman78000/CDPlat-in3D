# Lecteur USB (« docs/Cahier des charges — Lecteur USB dématérialisé.md »)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_USB est actif.
# Aucune cible du lecteur USB ne dépend du lecteur de CD ni du tuner : seules les
# bibliothèques communes (cdp_platform, cdp_audio, cdp_aac...) sont partagées.

set(_usb "${CMAKE_CURRENT_SOURCE_DIR}/usb")

# ---------------------------------------------------------------- moteur audio
add_library(cdp_usb_audio STATIC
    ${_usb}/audio/audio_engine.cpp
    ${_usb}/audio/replay_gain.cpp
    ${_usb}/audio/resampler.cpp
    ${_usb}/audio/track_source.cpp)
target_include_directories(cdp_usb_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_usb_audio PUBLIC
    cdp_platform cdp_audio cdp_aac cdp_ffmpeg Threads::Threads)
set_target_properties(cdp_usb_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_audio PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- outil
# Joint aux paquets à partir de la version candidate (jalon J6)
add_executable(usb_probe ${CMAKE_CURRENT_SOURCE_DIR}/tools/usb_probe.cpp)
target_link_libraries(usb_probe PRIVATE cdp_usb_audio)
target_compile_options(usb_probe PRIVATE ${CDP_WARNING_FLAGS})
if(WIN32)
    target_link_options(usb_probe PRIVATE /ENTRY:wmainCRTStartup)
endif()

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    cdp_add_test(test_usb_replaygain cdp_usb_audio)
    cdp_add_test(test_usb_audio cdp_usb_audio)
    cdp_add_test(test_usb_engine cdp_usb_audio)
    foreach(_test test_usb_audio test_usb_engine)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    endforeach()
    set_tests_properties(test_usb_audio test_usb_engine PROPERTIES TIMEOUT 120)
    # Les pistes AAC ont leur propre test : sans décodeur, il est « ignoré »
    add_test(NAME test_usb_aac COMMAND test_usb_audio --aac)
    set_tests_properties(test_usb_aac PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endif()
