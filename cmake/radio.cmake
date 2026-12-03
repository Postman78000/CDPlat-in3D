# Tuner de web radios (docs/CDC_tuner_webradio_3D.md)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_RADIO est actif.
# Aucune cible du tuner ne dépend d'une cible du lecteur de CD (règle 7) : seules
# les bibliothèques communes (cdp_platform, cdp_audio...) sont partagées.

set(_radio "${CMAKE_CURRENT_SOURCE_DIR}/radio")

# ---------------------------------------------------------------- moteur
add_library(cdp_radio_engine STATIC
    ${_radio}/band.cpp
    ${_radio}/config.cpp
    ${_radio}/countries_fr.cpp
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
    ${_radio}/text.cpp)
target_include_directories(cdp_radio_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${_radio})
target_link_libraries(cdp_radio_engine PUBLIC
    cdp_platform cdp_audio cdp_ffmpeg cdp_aac CURL::libcurl Threads::Threads
    nlohmann_json::nlohmann_json)
# Conversion des logos WebP (bibliothèque commune)
target_link_libraries(cdp_radio_engine PRIVATE cdp_ui_services)
target_compile_definitions(cdp_radio_engine PRIVATE CDP_VERSION="${PROJECT_VERSION}")
if(CDP_OS_WINDOWS)
    # wlanapi.dll manque sur certains Windows : chargement différé
    target_link_libraries(cdp_radio_engine PUBLIC ws2_32 iphlpapi wlanapi delayimp)
    target_link_options(cdp_radio_engine INTERFACE /DELAYLOAD:wlanapi.dll)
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
add_custom_command(
    OUTPUT "${_radio_generated}/radio_compact_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_radio_generated}"
    COMMAND ${CMAKE_COMMAND} -DSYMBOL=kCompactLayoutJson "-DINPUT=${_radio}/ressources/webradio_compact.json"
        "-DOUTPUT=${_radio_generated}/radio_compact_embedded.h" -P "${_radio}/surface/embed_layout.cmake"
    DEPENDS "${_radio}/ressources/webradio_compact.json" "${_radio}/surface/embed_layout.cmake"
    COMMENT "Integration de la mise en page compacte du tuner"
    VERBATIM)

add_library(cdp_radio_surface STATIC
    ${_radio}/surface/lcd_content.cpp
    ${_radio}/surface/radio_interaction.cpp
    ${_radio}/surface/radio_layout.cpp
    "${_radio_generated}/radio_embedded.h"
    "${_radio_generated}/radio_compact_embedded.h")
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
endif()
