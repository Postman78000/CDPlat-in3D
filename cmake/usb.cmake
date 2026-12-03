# Lecteur USB (« docs/Cahier des charges — Lecteur USB dématérialisé.md »)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_USB est actif.
# Aucune cible du lecteur USB ne dépend du lecteur de CD ni du tuner : seules les
# bibliothèques communes (cdp_platform, cdp_audio, cdp_aac...) sont partagées.

set(_usb "${CMAKE_CURRENT_SOURCE_DIR}/usb")

# ---------------------------------------------------------------- textes (ENF-14)
# usb_messages_fr.json : tous les textes affichés, embarqués dans le programme
set(_usb_messages_generated "${CMAKE_CURRENT_BINARY_DIR}/usb_messages_generated")
add_custom_command(
    OUTPUT "${_usb_messages_generated}/usb_messages_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_usb_messages_generated}"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_usb}/ressources/usb_messages_fr.json"
        "-DOUTPUT=${_usb_messages_generated}/usb_messages_embedded.h" -P "${_usb}/messages/embed_messages.cmake"
    DEPENDS "${_usb}/ressources/usb_messages_fr.json" "${_usb}/messages/embed_messages.cmake"
    COMMENT "Intégration des textes du lecteur USB"
    VERBATIM)
add_library(cdp_usb_messages STATIC
    ${_usb}/messages/messages.cpp
    "${_usb_messages_generated}/usb_messages_embedded.h")
target_include_directories(cdp_usb_messages PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(cdp_usb_messages PRIVATE "${_usb_messages_generated}")
target_link_libraries(cdp_usb_messages PUBLIC nlohmann_json::nlohmann_json)
set_target_properties(cdp_usb_messages PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_messages PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- moteur audio
add_library(cdp_usb_audio STATIC
    ${_usb}/io/buffered_reader.cpp
    ${_usb}/audio/audio_engine.cpp
    ${_usb}/audio/replay_gain.cpp
    ${_usb}/audio/resampler.cpp
    ${_usb}/audio/spectrum.cpp
    ${_usb}/audio/track_source.cpp)
target_include_directories(cdp_usb_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_usb_audio PUBLIC
    cdp_platform cdp_audio cdp_aac cdp_ffmpeg cdp_usb_messages Threads::Threads)
set_target_properties(cdp_usb_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_audio PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- bibliothèque
# TagLib 2.x (étiquettes) et SQLite (index, reprise). Sous Windows, ports vcpkg ;
# sous Linux, paquets de la distribution. CDP_TAGLIB_ROOT : racine d'en-têtes
# supplémentaire (paquets de développement extraits sans droits d'administrateur)
set(CDP_TAGLIB_ROOT "" CACHE PATH "Racine supplémentaire des en-têtes TagLib")
add_library(cdp_taglib INTERFACE)
add_library(cdp_sqlite INTERFACE)
if(CDP_OS_WINDOWS)
    find_package(taglib CONFIG REQUIRED)
    target_link_libraries(cdp_taglib INTERFACE TagLib::tag)
    find_package(unofficial-sqlite3 CONFIG REQUIRED)
    target_link_libraries(cdp_sqlite INTERFACE unofficial::sqlite3::sqlite3)
else()
    set(_taglib_hints "")
    if(CDP_TAGLIB_ROOT)
        set(_taglib_hints "${CDP_TAGLIB_ROOT}/usr/include")
    endif()
    find_path(CDP_TAGLIB_INCLUDE_DIR taglib/fileref.h HINTS ${_taglib_hints})
    find_library(CDP_TAGLIB_LIB NAMES tag libtag.so.2)
    if(NOT CDP_TAGLIB_INCLUDE_DIR OR NOT CDP_TAGLIB_LIB)
        message(FATAL_ERROR "TagLib introuvable (libtag1-dev), ou -DCDP_BUILD_USB=OFF")
    endif()
    target_include_directories(cdp_taglib SYSTEM INTERFACE ${CDP_TAGLIB_INCLUDE_DIR})
    target_link_libraries(cdp_taglib INTERFACE ${CDP_TAGLIB_LIB})
    find_package(SQLite3 REQUIRED)
    target_link_libraries(cdp_sqlite INTERFACE SQLite::SQLite3)
endif()

add_library(cdp_usb_library STATIC
    ${_usb}/library/formats.cpp
    ${_usb}/library/library_index.cpp
    ${_usb}/library/metadata_resolver.cpp
    ${_usb}/library/scanner.cpp
    ${_usb}/library/tag_reader.cpp
    ${_usb}/library/text.cpp
    ${_usb}/playback/play_queue.cpp
    ${_usb}/store/store.cpp)
target_include_directories(cdp_usb_library PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_usb_library PUBLIC cdp_platform cdp_taglib cdp_sqlite Threads::Threads)
set_target_properties(cdp_usb_library PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_library PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- sources (clés)
add_library(cdp_usb_sources STATIC
    ${_usb}/settings/usb_settings.cpp
    ${_usb}/sources/folder_tools.cpp
    ${_usb}/sources/key_tracker.cpp
    ${_usb}/sources/mountinfo.cpp
    ${_usb}/sources/source_manager.cpp)
if(CDP_OS_WINDOWS)
    target_sources(cdp_usb_sources PRIVATE
        ${_usb}/platform/win32/folder_picker.cpp
        ${_usb}/platform/win32/win32_watcher.cpp)
    target_link_libraries(cdp_usb_sources PUBLIC ole32 shell32 uuid)
else()
    find_path(CDP_UDEV_INCLUDE_DIR libudev.h)
    find_library(CDP_UDEV_LIB NAMES udev libudev.so.1)
    if(NOT CDP_UDEV_INCLUDE_DIR OR NOT CDP_UDEV_LIB)
        message(FATAL_ERROR "libudev introuvable (libudev-dev), ou -DCDP_BUILD_USB=OFF")
    endif()
    target_sources(cdp_usb_sources PRIVATE
        ${_usb}/platform/linux/folder_picker.cpp
        ${_usb}/platform/linux/linux_watcher.cpp)
    target_include_directories(cdp_usb_sources SYSTEM PRIVATE ${CDP_UDEV_INCLUDE_DIR})
    target_link_libraries(cdp_usb_sources PUBLIC ${CDP_UDEV_LIB})
endif()
target_include_directories(cdp_usb_sources PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_usb_sources PUBLIC cdp_usb_library cdp_usb_messages nlohmann_json::nlohmann_json)
set_target_properties(cdp_usb_sources PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_sources PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- pochettes en ligne
# CoverService : cache commun, MusicBrainz et Cover Art Archive (§7). Le réseau passe par
# IHttpClient, remplaçable dans les tests
add_library(cdp_usb_cover STATIC
    ${_usb}/cover/cover_service.cpp
    ${_usb}/cover/http_curl.cpp
    ${_usb}/cover/image_reduce.cpp
    ${_usb}/cover/mb_search.cpp)
target_include_directories(cdp_usb_cover PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(cdp_usb_cover SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
target_link_libraries(cdp_usb_cover PUBLIC cdp_usb_library cdp_ui_services cdp_online CURL::libcurl
    nlohmann_json::nlohmann_json Threads::Threads)
target_compile_definitions(cdp_usb_cover PUBLIC CDP_VERSION="${PROJECT_VERSION}")
set_target_properties(cdp_usb_cover PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_cover PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- logique d'écran
# Écran du lecteur USB : états, navigation, reprise, volume. Sans fenêtre
add_library(cdp_usb_ui STATIC
    ${_usb}/ui/local_cover.cpp
    ${_usb}/ui/usb_controller.cpp
    ${_usb}/ui/usb_setup.cpp
    ${_usb}/ui/usb_view.cpp)
target_include_directories(cdp_usb_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
target_link_libraries(cdp_usb_ui PUBLIC cdp_usb_audio cdp_usb_library cdp_usb_sources cdp_usb_cover
    nlohmann_json::nlohmann_json)
set_target_properties(cdp_usb_ui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_ui PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- surface
# Mise en page de la façade, contenu de l'afficheur et contacts, sans GPU : les mêmes
# règles servent la 3D et la page 2D. La 3D partage ses types géométriques (en-têtes seuls)
set(_usb_generated "${CMAKE_CURRENT_BINARY_DIR}/usb_generated")
add_custom_command(
    OUTPUT "${_usb_generated}/usb_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_usb_generated}"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_usb}/ressources/usb.json"
        "-DOUTPUT=${_usb_generated}/usb_embedded.h" -P "${_usb}/surface/embed_layout.cmake"
    DEPENDS "${_usb}/ressources/usb.json" "${_usb}/surface/embed_layout.cmake"
    COMMENT "Intégration de la mise en page du lecteur USB"
    VERBATIM)
add_custom_command(
    OUTPUT "${_usb_generated}/usb_compact_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_usb_generated}"
    COMMAND ${CMAKE_COMMAND} -DSYMBOL=kCompactLayoutJson "-DINPUT=${_usb}/ressources/usb_compact.json"
        "-DOUTPUT=${_usb_generated}/usb_compact_embedded.h" -P "${_usb}/surface/embed_layout.cmake"
    DEPENDS "${_usb}/ressources/usb_compact.json" "${_usb}/surface/embed_layout.cmake"
    COMMENT "Intégration de la mise en page compacte du lecteur USB"
    VERBATIM)
add_library(cdp_usb_surface STATIC
    ${_usb}/surface/key_sequence.cpp
    ${_usb}/surface/usb_interaction.cpp
    ${_usb}/surface/usb_layout.cpp
    ${_usb}/surface/usb_lcd.cpp
    "${_usb_generated}/usb_embedded.h"
    "${_usb_generated}/usb_compact_embedded.h")
target_include_directories(cdp_usb_surface PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/common)
target_include_directories(cdp_usb_surface PRIVATE "${_usb_generated}")
target_link_libraries(cdp_usb_surface PUBLIC cdp_usb_ui cdp_text)
set_target_properties(cdp_usb_surface PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_surface PRIVATE ${CDP_WARNING_FLAGS})

# ---------------------------------------------------------------- outil
# Joint aux paquets à partir de la version candidate (jalon J6)
add_executable(usb_probe ${CMAKE_CURRENT_SOURCE_DIR}/tools/usb_probe.cpp)
target_link_libraries(usb_probe PRIVATE cdp_usb_audio cdp_usb_library cdp_usb_sources)
target_compile_options(usb_probe PRIVATE ${CDP_WARNING_FLAGS})
if(WIN32)
    target_link_options(usb_probe PRIVATE /ENTRY:wmainCRTStartup)
endif()
install(TARGETS usb_probe RUNTIME DESTINATION ${CDP_PROBE_INSTALL_DIR})

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    cdp_add_test(test_usb_io cdp_usb_audio)
    cdp_add_test(test_usb_network cdp_usb_audio)
    cdp_add_test(test_usb_sources cdp_usb_sources)
    foreach(_test test_usb_io test_usb_network test_usb_sources)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    endforeach()
    set_tests_properties(test_usb_io test_usb_network test_usb_sources PROPERTIES TIMEOUT 120)
    cdp_add_test(test_usb_surface cdp_usb_surface)
    cdp_add_test(test_usb_key_sequence cdp_usb_surface)
    cdp_add_test(test_usb_compact_layout cdp_usb_surface)
    cdp_add_test(test_usb_messages cdp_usb_messages)
    target_compile_definitions(test_usb_messages PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_usb_controller cdp_usb_ui)
    target_include_directories(test_usb_controller PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    cdp_add_test(test_usb_cover cdp_usb_ui)
    target_include_directories(test_usb_cover PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_compile_definitions(test_usb_cover PRIVATE
        CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    cdp_add_test(test_usb_spectrum cdp_usb_audio)
    cdp_add_test(test_usb_cover_service cdp_usb_cover)
    target_include_directories(test_usb_cover_service PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_compile_definitions(test_usb_cover_service PRIVATE
        CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    set_tests_properties(test_usb_cover_service PROPERTIES TIMEOUT 120)
    target_compile_definitions(test_usb_controller PRIVATE
        CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    set_tests_properties(test_usb_controller PROPERTIES TIMEOUT 300)
    cdp_add_test(test_usb_text cdp_usb_library)
    cdp_add_test(test_usb_metadata cdp_usb_library)
    cdp_add_test(test_usb_queue cdp_usb_library)
    cdp_add_test(test_usb_store cdp_usb_library)
    cdp_add_test(test_usb_scanner cdp_usb_library)
    foreach(_test test_usb_store test_usb_scanner)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/usb")
    endforeach()
    set_tests_properties(test_usb_store test_usb_scanner PROPERTIES TIMEOUT 120)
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

# ---------------------------------------------------------------- page 2D
# Description de la façade et gestes de la page 2D : sans WebView, donc testables
add_library(cdp_usb_web_model STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/usb_web/usb_web_model.cpp)
target_include_directories(cdp_usb_web_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/usb_web)
target_link_libraries(cdp_usb_web_model PUBLIC cdp_usb_surface)
set_target_properties(cdp_usb_web_model PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_usb_web_model PRIVATE ${CDP_WARNING_FLAGS})
list(APPEND CDP_TARGETS cdp_usb_web_model)

# Le lecteur USB dans l'hôte 2D
if(TARGET player_champagne_web)
    add_library(cdp_usb_web_appliance STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/plugins/usb_web/usb_web_appliance.cpp)
    set_target_properties(cdp_usb_web_appliance PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(cdp_usb_web_appliance PUBLIC cdp_usb_web_model cdp_web_core cdp_host)
    target_compile_options(cdp_usb_web_appliance PRIVATE ${CDP_WARNING_FLAGS})
    list(APPEND CDP_TARGETS cdp_usb_web_appliance)
    target_link_libraries(player_champagne_web PRIVATE cdp_usb_web_appliance)
    target_compile_definitions(player_champagne_web PRIVATE CDP_HAS_USB=1)
endif()
if(CDP_BUILD_TESTS)
    cdp_add_test(test_usb_web cdp_usb_web_model)
endif()
