# Tuner de web radios (docs/CDC_tuner_webradio_3D.md)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_RADIO est actif.
# Aucune cible du tuner ne dépend d'une cible du lecteur de CD (règle 7) : seules
# les bibliothèques communes (cdp_platform, cdp_audio...) sont partagées.

set(_radio "${CMAKE_CURRENT_SOURCE_DIR}/radio")

# ---------------------------------------------------------------- FFmpeg
# Réception, découpage et décodage des formats libres. Sous Windows, port vcpkg
# de surcharge compilé sans AAC (vcpkg-overlay/ffmpeg) ; sous Linux, les
# bibliothèques de la distribution. CDP_FFMPEG_ROOT : racine d'en-têtes
# supplémentaire (paquets de développement extraits sans droits d'administrateur)
set(CDP_FFMPEG_ROOT "" CACHE PATH "Racine supplémentaire des en-têtes FFmpeg")
add_library(cdp_ffmpeg INTERFACE)
if(CDP_OS_WINDOWS)
    find_package(FFMPEG REQUIRED)
    target_include_directories(cdp_ffmpeg SYSTEM INTERFACE ${FFMPEG_INCLUDE_DIRS})
    target_link_directories(cdp_ffmpeg INTERFACE ${FFMPEG_LIBRARY_DIRS})
    target_link_libraries(cdp_ffmpeg INTERFACE ${FFMPEG_LIBRARIES})
else()
    set(_ffmpeg_hints "")
    if(CDP_FFMPEG_ROOT)
        set(_ffmpeg_hints "${CDP_FFMPEG_ROOT}/usr/include/${CMAKE_LIBRARY_ARCHITECTURE}"
                          "${CDP_FFMPEG_ROOT}/usr/include")
    endif()
    find_path(CDP_FFMPEG_INCLUDE_DIR libavformat/avformat.h HINTS ${_ffmpeg_hints})
    # avconfig.h dépend de l'architecture sous Debian
    find_path(CDP_FFMPEG_ARCH_INCLUDE_DIR libavutil/avconfig.h HINTS ${_ffmpeg_hints})
    if(NOT CDP_FFMPEG_INCLUDE_DIR OR NOT CDP_FFMPEG_ARCH_INCLUDE_DIR)
        message(FATAL_ERROR "Tuner : en-têtes FFmpeg introuvables (libavformat-dev, "
            "libavcodec-dev, libswresample-dev), ou -DCDP_BUILD_RADIO=OFF")
    endif()
    target_include_directories(cdp_ffmpeg SYSTEM INTERFACE
        ${CDP_FFMPEG_INCLUDE_DIR} ${CDP_FFMPEG_ARCH_INCLUDE_DIR})
    foreach(_lib avformat avcodec swresample avutil)
        string(TOUPPER ${_lib} _upper)
        # Sans les liens des paquets de développement, le SONAME est utilisé
        set(_version "${CDP_FFMPEG_INCLUDE_DIR}/lib${_lib}/version_major.h")
        if(NOT EXISTS "${_version}")   # libavutil
            set(_version "${CDP_FFMPEG_INCLUDE_DIR}/lib${_lib}/version.h")
        endif()
        file(STRINGS "${_version}" _major_line REGEX "define LIB${_upper}_VERSION_MAJOR")
        string(REGEX MATCH "[0-9]+$" _major "${_major_line}")
        find_library(CDP_${_upper}_LIB NAMES ${_lib} "lib${_lib}.so.${_major}" REQUIRED)
        target_link_libraries(cdp_ffmpeg INTERFACE ${CDP_${_upper}_LIB})
    endforeach()
endif()

# ---------------------------------------------------------------- moteur
add_library(cdp_radio_engine STATIC
    ${_radio}/band.cpp
    ${_radio}/config.cpp
    ${_radio}/countries_fr.cpp
    ${_radio}/decoder_help.cpp
    ${_radio}/device_sink.cpp
    ${_radio}/files.cpp
    ${_radio}/logo.cpp
    ${_radio}/network_status.cpp
    ${_radio}/playlist.cpp
    ${_radio}/preset_store.cpp
    ${_radio}/radio_engine.cpp
    ${_radio}/radio_setup.cpp
    ${_radio}/station.cpp
    ${_radio}/station_directory.cpp
    ${_radio}/stream_player.cpp
    ${_radio}/text.cpp
    ${_radio}/decoders/aac_chain.cpp
    ${_radio}/decoders/aac_factory.cpp
    ${_radio}/decoders/adts.cpp
    ${_radio}/decoders/libav_aac.cpp)
target_include_directories(cdp_radio_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${_radio})
target_link_libraries(cdp_radio_engine PUBLIC
    cdp_platform cdp_audio cdp_ffmpeg CURL::libcurl Threads::Threads
    nlohmann_json::nlohmann_json)
# Conversion des logos WebP (bibliothèque commune)
target_link_libraries(cdp_radio_engine PRIVATE cdp_ui_services)
target_compile_definitions(cdp_radio_engine PRIVATE CDP_VERSION="${PROJECT_VERSION}")
if(CDP_OS_WINDOWS)
    target_sources(cdp_radio_engine PRIVATE ${_radio}/decoders/mf_aac.cpp)
    # mfplat.dll est chargée à l'exécution ; wlanapi.dll manque sur certains
    # Windows : chargement différé
    target_link_libraries(cdp_radio_engine PUBLIC
        ws2_32 iphlpapi wlanapi ole32 mfuuid wmcodecdspuuid delayimp)
    target_link_options(cdp_radio_engine INTERFACE /DELAYLOAD:wlanapi.dll)
else()
    target_sources(cdp_radio_engine PRIVATE ${_radio}/decoders/gstreamer_aac.cpp)
    target_link_libraries(cdp_radio_engine PUBLIC ${CMAKE_DL_LIBS})
endif()
set_target_properties(cdp_radio_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_radio_engine PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- logique d'écran
add_library(cdp_radio_ui STATIC
    ${_radio}/ui/radio_ui_controller.cpp
    ${_radio}/ui/radio_view.cpp)
target_link_libraries(cdp_radio_ui PUBLIC cdp_radio_engine)
set_target_properties(cdp_radio_ui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_radio_ui PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- surface
# Mise en page des façades, contacts et contenu de l'afficheur, sans GPU : les
# mêmes règles servent la 3D et la page 2D. La 3D partage ses types
# géométriques (en-têtes seuls)
set(_radio_generated "${CMAKE_CURRENT_BINARY_DIR}/radio_generated")
add_custom_command(
    OUTPUT "${_radio_generated}/radio_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_radio_generated}"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_radio}/ressources/webradio.json"
        "-DOUTPUT=${_radio_generated}/radio_embedded.h" -P "${_radio}/surface/embed_layout.cmake"
    DEPENDS "${_radio}/ressources/webradio.json" "${_radio}/surface/embed_layout.cmake"
    COMMENT "Intégration de la mise en page du tuner"
    VERBATIM)

add_library(cdp_radio_surface STATIC
    ${_radio}/surface/lcd_content.cpp
    ${_radio}/surface/radio_interaction.cpp
    ${_radio}/surface/radio_layout.cpp
    "${_radio_generated}/radio_embedded.h")
target_include_directories(cdp_radio_surface PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/common)
target_include_directories(cdp_radio_surface PRIVATE "${_radio_generated}")
target_link_libraries(cdp_radio_surface PUBLIC cdp_radio_ui cdp_text)
set_target_properties(cdp_radio_surface PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_radio_surface PRIVATE ${CDP_WARNING_FLAGS})

# Page 2D du tuner, sans WebView : description, gestes et état
add_library(cdp_radio_web STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/radio_web/radio_web_model.cpp)
target_include_directories(cdp_radio_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/radio_web)
target_link_libraries(cdp_radio_web PUBLIC cdp_radio_surface)
set_target_properties(cdp_radio_web PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_radio_web PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- outil
add_executable(webradio_probe tools/webradio_probe.cpp)
target_link_libraries(webradio_probe PRIVATE cdp_radio_engine)
target_compile_options(webradio_probe PRIVATE ${CDP_WARNING_FLAGS})
install(TARGETS webradio_probe RUNTIME DESTINATION ${CDP_PROBE_INSTALL_DIR})

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    foreach(_test test_station_directory test_icy test_presets test_aac_decoders
                  test_stream_player)
        cdp_add_test(${_test} cdp_radio_engine)
    endforeach()
    set_tests_properties(test_stream_player PROPERTIES TIMEOUT 120)
    cdp_add_test(test_radio_ui_controller cdp_radio_ui)
    cdp_add_test(test_vu_ballistics cdp_radio_ui)
    cdp_add_test(test_installer_countries cdp_radio_engine)
    target_compile_definitions(test_installer_countries PRIVATE
        CDP_TEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    if(CDP_OS_LINUX)
        add_test(NAME test_debconf
            COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_debconf.sh
                ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
    cdp_add_test(test_radio_web cdp_radio_web)
    if(CDP_OS_WINDOWS)
        # Le FFmpeg fourni avec le programme ne contient aucun AAC (règle 8)
        cdp_add_test(test_codecs_fournis cdp_ffmpeg)
    endif()
endif()
