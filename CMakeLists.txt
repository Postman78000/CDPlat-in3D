cmake_minimum_required(VERSION 3.21)
project(cdplat-in3d VERSION 3.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# exe et plugins doivent partager le même CRT dynamique (objets std:: à travers la frontière)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Android (NDK) : CMAKE_SYSTEM_NAME vaut « Android » ; ce n'est ni Windows ni Linux pour ce projet
# (cahier des charges Android, EF-AND-01 et EF-AND-05)
set(CDP_OS_ANDROID FALSE)
if(WIN32)
    set(CDP_OS_WINDOWS TRUE)
    set(CDP_OS_LINUX FALSE)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(CDP_OS_WINDOWS FALSE)
    set(CDP_OS_LINUX FALSE)
    set(CDP_OS_ANDROID TRUE)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(CDP_OS_WINDOWS FALSE)
    set(CDP_OS_LINUX TRUE)
else()
    message(FATAL_ERROR "Plateforme non supportée : ${CMAKE_SYSTEM_NAME}")
endif()

# ============================================================================
# Options (cahier des charges §4)
# ============================================================================
option(ENABLE_DEBUG "Enable debug console output" ON)
option(CDP_BUILD_LEGACY_FB_PLUGIN "Construire l'ancien plugin framebuffer/SDL2 (Linux)" OFF)
# Android : ni lecteur de CD, ni WebView, ni outils ; les tests se lancent par adb
# (tests/android), pas par ctest sur la machine de compilation
if(CDP_OS_ANDROID)
    set(_cdp_cd_build_default OFF)
    set(_cdp_tests_default OFF)
else()
    set(_cdp_cd_build_default ON)
    set(_cdp_tests_default ON)
endif()
option(CDP_BUILD_CD "Construire le lecteur de CD (moteur, bluetooth, infrarouge)" ${_cdp_cd_build_default})
option(CDP_BUILD_TESTS "Construire le harness et les tests" ${_cdp_tests_default})
option(CDP_BUILD_TOOLS "Construire les outils (Linux)" ${CDP_OS_LINUX})
option(CDP_BUILD_GLES_PLUGIN "Construire l'interface 3D OpenGL ES" ON)
option(CDP_BUILD_RADIO "Construire le tuner de web radios" ON)
option(CDP_BUILD_USB "Construire le lecteur USB" ON)
option(CDP_WEBVIEW_DEVTOOLS "Outils de développement de la WebView" OFF)

set(CDP_UI "WEBVIEW" CACHE STRING "Technologie d'interface")
set_property(CACHE CDP_UI PROPERTY STRINGS WEBVIEW)

if(CDP_OS_LINUX)
    set(_cdp_cd_default LIBCDIO)
    set(_cdp_audio_default ALSA)
elseif(CDP_OS_ANDROID)
    set(_cdp_cd_default NONE)
    set(_cdp_audio_default MINIAUDIO)
else()
    set(_cdp_cd_default WIN32)
    set(_cdp_audio_default MINIAUDIO)
endif()
set(CDP_CD_BACKEND "${_cdp_cd_default}" CACHE STRING "LIBCDIO, WIN32 ou NONE (Android)")
set(CDP_AUDIO_BACKEND "${_cdp_audio_default}" CACHE STRING "ALSA ou MINIAUDIO")
set_property(CACHE CDP_CD_BACKEND PROPERTY STRINGS LIBCDIO WIN32 NONE)
set_property(CACHE CDP_AUDIO_BACKEND PROPERTY STRINGS ALSA MINIAUDIO)

if(NOT CDP_UI STREQUAL "WEBVIEW")
    message(FATAL_ERROR "CDP_UI=${CDP_UI} invalide (seule valeur : WEBVIEW)")
endif()
if(NOT CDP_CD_BACKEND MATCHES "^(LIBCDIO|WIN32|NONE)$")
    message(FATAL_ERROR "CDP_CD_BACKEND=${CDP_CD_BACKEND} invalide")
endif()
if(NOT CDP_AUDIO_BACKEND MATCHES "^(ALSA|MINIAUDIO)$")
    message(FATAL_ERROR "CDP_AUDIO_BACKEND=${CDP_AUDIO_BACKEND} invalide")
endif()
if(CDP_OS_ANDROID AND CDP_BUILD_CD)
    message(FATAL_ERROR "Le lecteur de CD n'existe pas sur Android (-DCDP_BUILD_CD=OFF)")
endif()
if(CDP_OS_LINUX AND CDP_CD_BACKEND STREQUAL "WIN32")
    message(FATAL_ERROR "CDP_CD_BACKEND=WIN32 est réservé à Windows")
endif()
if(CDP_OS_WINDOWS AND CDP_CD_BACKEND STREQUAL "LIBCDIO")
    message(FATAL_ERROR "CDP_CD_BACKEND=LIBCDIO est réservé à Linux")
endif()
if(CDP_OS_WINDOWS AND CDP_AUDIO_BACKEND STREQUAL "ALSA")
    message(FATAL_ERROR "CDP_AUDIO_BACKEND=ALSA est réservé à Linux")
endif()
if(CDP_OS_WINDOWS AND CDP_BUILD_LEGACY_FB_PLUGIN)
    message(FATAL_ERROR "CDP_BUILD_LEGACY_FB_PLUGIN est réservé à Linux")
endif()

if(ENABLE_DEBUG)
    add_compile_definitions(DEBUG_ENABLED)
    message(STATUS "Debug output: ENABLED")
else()
    message(STATUS "Debug output: DISABLED")
endif()

# Macros toujours définies à 0 ou 1.
# La comparaison passe par des guillemets : sans eux, "WIN32" désignerait la
# variable CMake WIN32.
foreach(_pair "_cd_libcdio;CDP_CD_BACKEND;LIBCDIO" "_cd_win32;CDP_CD_BACKEND;WIN32"
              "_audio_alsa;CDP_AUDIO_BACKEND;ALSA" "_audio_mini;CDP_AUDIO_BACKEND;MINIAUDIO")
    list(GET _pair 0 _out)
    list(GET _pair 1 _var)
    list(GET _pair 2 _expected)
    if("${${_var}}" STREQUAL "${_expected}")
        set(${_out} 1)
    else()
        set(${_out} 0)
    endif()
endforeach()
add_compile_definitions(
    CDP_CD_LIBCDIO=${_cd_libcdio}
    CDP_CD_WIN32=${_cd_win32}
    CDP_AUDIO_ALSA=${_audio_alsa}
    CDP_AUDIO_MINIAUDIO=${_audio_mini}
)

# ============================================================================
# Services de plateforme (communs Linux / Windows)
# ============================================================================
if(CDP_OS_WINDOWS)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    set(CDP_WARNING_FLAGS /W4 /permissive- /utf-8 /EHsc)
else()
    set(CDP_WARNING_FLAGS -Wall -Wextra -O2)
endif()

add_library(cdp_platform STATIC
    core/equalizer.cpp
    core/platform_paths.cpp
    core/plugin_loader.cpp
)
set_target_properties(cdp_platform PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_platform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)
target_link_libraries(cdp_platform PUBLIC ${CMAKE_DL_LIBS})
target_link_libraries(cdp_platform PRIVATE nlohmann_json::nlohmann_json)
if(CDP_OS_ANDROID)
    # Services du syst�me par JNI : r�seau et s�lecteur de dossier (EF-AND-37, EF-AND-48)
    target_sources(cdp_platform PRIVATE core/android_bridge.cpp)
endif()
if(CDP_OS_WINDOWS)
    target_link_libraries(cdp_platform PUBLIC shell32 ole32)
endif()
target_compile_options(cdp_platform PRIVATE ${CDP_WARNING_FLAGS})

# SQLite : base unique de l'utilisateur (CD, lecteur USB, webradios), commune à tous les appareils
# (issue #26). Sous Windows et Android, port vcpkg ; sous Linux, paquet de la distribution
add_library(cdp_sqlite INTERFACE)
if(CDP_OS_WINDOWS OR CDP_OS_ANDROID)
    find_package(unofficial-sqlite3 CONFIG REQUIRED)
    target_link_libraries(cdp_sqlite INTERFACE unofficial::sqlite3::sqlite3)
else()
    find_package(SQLite3 REQUIRED)
    target_link_libraries(cdp_sqlite INTERFACE SQLite::SQLite3)
endif()
find_package(Threads REQUIRED)

add_library(cdp_userdb STATIC core/user_db.cpp)
set_target_properties(cdp_userdb PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_userdb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(cdp_userdb PUBLIC cdp_platform cdp_sqlite Threads::Threads)
target_compile_options(cdp_userdb PRIVATE ${CDP_WARNING_FLAGS})

if(CDP_BUILD_TESTS)
    enable_testing()

    add_executable(plugin_harness tests/plugin_harness.cpp)
    target_link_libraries(plugin_harness PRIVATE cdp_platform)
    target_compile_options(plugin_harness PRIVATE ${CDP_WARNING_FLAGS})

    function(cdp_add_test name)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE cdp_platform ${ARGN})
        target_compile_options(${name} PRIVATE ${CDP_WARNING_FLAGS})
        # En compilation croisée, les tests exigent un émulateur (qemu)
        if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
            add_test(NAME ${name} COMMAND ${name})
        endif()
    endfunction()

    cdp_add_test(test_platform)
    cdp_add_test(test_user_db cdp_userdb)
    cdp_add_test(test_equalizer)
    cdp_add_test(test_system_volume cdp_audio)
    # Bibliothèque commune du choix de la sortie Bluetooth (en-tête seul)
    add_executable(test_bluetooth_picker tests/test_bluetooth_picker.cpp)
    target_include_directories(test_bluetooth_picker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_bluetooth_picker PRIVATE cdp_platform)
    target_compile_options(test_bluetooth_picker PRIVATE ${CDP_WARNING_FLAGS})
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_bluetooth_picker COMMAND test_bluetooth_picker)
    endif()

    add_library(fake_plugin MODULE tests/fake_plugin.cpp)
    set_target_properties(fake_plugin PROPERTIES PREFIX "")
    target_include_directories(fake_plugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(fake_plugin PRIVATE ${CDP_WARNING_FLAGS})
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME harness_fake_plugin
                 COMMAND plugin_harness --plugin $<TARGET_FILE:fake_plugin> --frames 500)
        # 8 événements simulés : le plugin chargé doit tous les recevoir
        set_tests_properties(harness_fake_plugin PROPERTIES
                             PASS_REGULAR_EXPRESSION "frames=500 events=7")
    endif()
endif()

# ============================================================================
# Dépendances communes
# ============================================================================
find_package(Threads REQUIRED)
find_package(CURL REQUIRED)
find_package(nlohmann_json 3.11 CONFIG REQUIRED)

# Briques communes de l'accès en ligne : file unique des requêtes MusicBrainz (une par seconde
# pour tout le programme) et index commun des pochettes (EF-COV-05, EF-COV-06)
# Réglages d'affichage (type d'écran, main) : sans dépendance graphique
add_library(cdp_display STATIC core/display_settings.cpp)
set_target_properties(cdp_display PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(cdp_display PUBLIC cdp_platform nlohmann_json::nlohmann_json)
target_compile_options(cdp_display PRIVATE ${CDP_WARNING_FLAGS})

add_library(cdp_online STATIC
    plugins/common/online/request_gate.cpp
    plugins/common/online/sha1.cpp
    plugins/common/online/cover_index.cpp)
set_target_properties(cdp_online PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_online PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_online PUBLIC cdp_platform cdp_userdb Threads::Threads nlohmann_json::nlohmann_json)
target_compile_options(cdp_online PRIVATE ${CDP_WARNING_FLAGS})

set(CDP_ENGINE_LIBS cdp_platform cdp_online Threads::Threads CURL::libcurl nlohmann_json::nlohmann_json)
set(CDP_ENGINE_INCLUDES "")
set(CDP_ENGINE_DEFINES "")
set(CDP_AUDIO_LIBS "")

# ============================================================================
# Dépendances Windows (vcpkg + SDK)
# ============================================================================
if(CDP_OS_WINDOWS)
    find_package(FFTW3 CONFIG REQUIRED)
    list(APPEND CDP_AUDIO_LIBS FFTW3::fftw3)
    list(APPEND CDP_ENGINE_LIBS bcrypt)
    set(CDP_WITH_BLUETOOTH OFF)
    set(CDP_WITH_IR_GPIO OFF)
endif()
# Android : bibliothèques du triplet vcpkg arm64-android ou x64-android ; ni Bluetooth ni
# infrarouge pilotés par l'application (le Bluetooth est celui du système)
if(CDP_OS_ANDROID)
    find_package(FFTW3 CONFIG REQUIRED)
    list(APPEND CDP_AUDIO_LIBS FFTW3::fftw3 ${CMAKE_DL_LIBS} m log android)
    set(CDP_WITH_BLUETOOTH OFF)
    set(CDP_WITH_IR_GPIO OFF)
endif()
if(CDP_AUDIO_BACKEND STREQUAL "MINIAUDIO")
    find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h PATH_SUFFIXES miniaudio REQUIRED)
    list(APPEND CDP_ENGINE_INCLUDES ${MINIAUDIO_INCLUDE_DIR})
endif()

# ============================================================================
# Dépendances Linux
# ============================================================================
if(CDP_OS_LINUX)
    find_package(OpenSSL REQUIRED)
    find_library(FFTW3_LIB fftw3 REQUIRED)

    # Some environments expose only versioned SONAME files (e.g. libcdio.so.19)
    # without development symlinks (libcdio.so). Keep lookup robust for cross-builds.
    find_library(CDIO_LIB NAMES cdio libcdio.so.19 libcdio.so REQUIRED)
    find_library(CDIO_CDDA_LIB NAMES cdio_cdda libcdio_cdda.so.2 libcdio_cdda.so REQUIRED)
    find_library(CDIO_PARANOIA_LIB NAMES cdio_paranoia libcdio_paranoia.so.2 libcdio_paranoia.so REQUIRED)

    list(APPEND CDP_AUDIO_LIBS ${FFTW3_LIB})
    list(APPEND CDP_ENGINE_LIBS OpenSSL::Crypto
         ${CDIO_LIB} ${CDIO_CDDA_LIB} ${CDIO_PARANOIA_LIB})

    if(CDP_AUDIO_BACKEND STREQUAL "ALSA")
        find_package(ALSA REQUIRED)
        list(APPEND CDP_AUDIO_LIBS ${ALSA_LIBRARIES})
        list(APPEND CDP_ENGINE_INCLUDES ${ALSA_INCLUDE_DIRS})
    else()
        list(APPEND CDP_AUDIO_LIBS ${CMAKE_DL_LIBS} m)
    endif()

    # Disc ID : libdiscid si présente, sinon calcul interne
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(DISCID libdiscid>=0.6.0)
    endif()
    option(CDP_WITH_LIBDISCID "Calculer le Disc ID avec libdiscid" ${DISCID_FOUND})
    if(CDP_WITH_LIBDISCID)
        if(NOT DISCID_FOUND)
            message(FATAL_ERROR "CDP_WITH_LIBDISCID=ON mais libdiscid est introuvable (libdiscid-dev)")
        endif()
        list(APPEND CDP_ENGINE_LIBS ${DISCID_LIBRARIES})
        list(APPEND CDP_ENGINE_INCLUDES ${DISCID_INCLUDE_DIRS})
        list(APPEND CDP_ENGINE_DEFINES CDP_HAS_LIBDISCID=1)
    endif()

    # IR GPIO : nécessite libgpiod >= 2
    find_library(GPIOD_LIB gpiod)
    if(GPIOD_LIB)
        option(CDP_WITH_IR_GPIO "Télécommande IR via GPIO (libgpiod)" ON)
    else()
        option(CDP_WITH_IR_GPIO "Télécommande IR via GPIO (libgpiod)" OFF)
    endif()
    if(CDP_WITH_IR_GPIO AND NOT GPIOD_LIB)
        message(FATAL_ERROR "CDP_WITH_IR_GPIO=ON mais libgpiod est introuvable (libgpiod-dev)")
    endif()

    find_library(BLUETOOTH_LIB bluetooth)
    if(BLUETOOTH_LIB)
        option(CDP_WITH_BLUETOOTH "Bluetooth via BlueZ" ON)
    else()
        option(CDP_WITH_BLUETOOTH "Bluetooth via BlueZ" OFF)
    endif()
    if(CDP_WITH_BLUETOOTH AND NOT BLUETOOTH_LIB)
        message(FATAL_ERROR "CDP_WITH_BLUETOOTH=ON mais libbluetooth est introuvable (libbluetooth-dev)")
    endif()
endif()
message(STATUS "IR GPIO: ${CDP_WITH_IR_GPIO} ; Bluetooth: ${CDP_WITH_BLUETOOTH}")

# ============================================================================
# Audio commun : sortie PCM et analyseur de spectre (lecteur de CD et tuner)
# ============================================================================
add_library(cdp_audio STATIC
    core/audio_spectrum_analyzer.cpp
    core/spectrum_lcd_adapter.cpp
    src/AudioOutput.cpp
    src/PcmOutput.cpp
    src/SystemVolume.cpp
)
set_target_properties(cdp_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(cdp_audio PUBLIC cdp_platform Threads::Threads ${CDP_AUDIO_LIBS})
target_compile_definitions(cdp_audio PUBLIC ${CDP_ENGINE_DEFINES})
target_include_directories(cdp_audio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CDP_ENGINE_INCLUDES}
)
target_compile_options(cdp_audio PRIVATE ${CDP_WARNING_FLAGS})

# ============================================================================
# Core Player Engine (static library)
# ============================================================================
if(CDP_BUILD_CD)
add_library(player_engine STATIC
    core/player_engine.cpp
    src/CDDrive.cpp
    src/AudioPlayer.cpp
    src/MusicBrainzClient.cpp
    src/CdDiscStore.cpp
    src/BluetoothSppServer.cpp
    src/BluetoothHidHostListener.cpp
    src/BluetoothManager.cpp
)

set_target_properties(player_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(player_engine PUBLIC cdp_audio cdp_userdb ${CDP_ENGINE_LIBS})
target_compile_definitions(player_engine PUBLIC ${CDP_ENGINE_DEFINES})

if(CDP_WITH_BLUETOOTH)
    target_compile_definitions(player_engine PUBLIC CDP_HAS_BLUEZ=1)
    target_link_libraries(player_engine PUBLIC ${BLUETOOTH_LIB})
endif()

if(CDP_WITH_IR_GPIO)
    target_sources(player_engine PRIVATE src/ir_remote_handler.cpp)
    target_compile_definitions(player_engine PUBLIC CDP_HAS_GPIOD=1 HAVE_GPIOD)
    target_link_libraries(player_engine PUBLIC ${GPIOD_LIB})
endif()

target_include_directories(player_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CDP_ENGINE_INCLUDES}
)

set(CDP_TARGETS player_engine)
else()
    set(CDP_TARGETS "")
endif()

# ============================================================================
# Logique d'interface, indépendante du moteur et de la WebView
# ============================================================================
# Textes des afficheurs, communs aux deux appareils
add_library(cdp_text STATIC plugins/common/text_utils.cpp)
set_target_properties(cdp_text PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_text PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cdp_text PRIVATE ${CDP_WARNING_FLAGS})

add_library(cdp_ui_core STATIC
    plugins/player_champagne_web/layout_model.cpp
    plugins/player_champagne_web/ui_controller.cpp
)
set_target_properties(cdp_ui_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_ui_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_ui_core PUBLIC cdp_text cdp_ui_shared nlohmann_json::nlohmann_json)
list(APPEND CDP_TARGETS cdp_ui_core)

# Pack d'interface : bibliothèque, outil cdpack, clés, tests
include(cmake/ui_pack.cmake)

# libwebp (BSD-3-Clause) : conversion des pochettes WebP en PNG
find_package(WebP CONFIG QUIET)
if(TARGET WebP::webp)
    set(CDP_WEBP_LIBRARY WebP::webp)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CDP_WEBP REQUIRED IMPORTED_TARGET libwebp)
    set(CDP_WEBP_LIBRARY PkgConfig::CDP_WEBP)
endif()

# Services communs aux deux interfaces (pochettes)
add_library(cdp_ui_services STATIC
    plugins/common/cover_art_service.cpp
    plugins/common/image_convert.cpp
    plugins/common/ui_support.cpp)
set_target_properties(cdp_ui_services PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_ui_services PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_ui_services PUBLIC
    cdp_platform cdp_online CURL::libcurl Threads::Threads nlohmann_json::nlohmann_json)
target_link_libraries(cdp_ui_services PRIVATE ${CDP_WEBP_LIBRARY})
target_include_directories(cdp_ui_services SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
list(APPEND CDP_TARGETS cdp_ui_services)

# Hôte de la mini-chaîne : appareil actif et bascule, sans règle d'appareil
add_library(cdp_host STATIC plugins/common/host/source_switcher.cpp)
set_target_properties(cdp_host PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_host PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_host PUBLIC nlohmann_json::nlohmann_json)
target_compile_options(cdp_host PRIVATE ${CDP_WARNING_FLAGS})

# ============================================================================
# Plugin d'interface WebView
# ============================================================================
set(_cdp_web_default ON)
if(CDP_OS_ANDROID)
    set(_cdp_web_default OFF)   # pas de WebView native : la 3D est obligatoire (H3)
endif()
if(CDP_OS_LINUX)
    set(_cdp_web_default OFF)
    if(PkgConfig_FOUND)
        pkg_check_modules(WEBKITGTK QUIET webkit2gtk-4.1 gtk+-3.0)
        if(WEBKITGTK_FOUND)
            set(_cdp_web_default ON)
        endif()
    endif()
endif()
option(CDP_BUILD_WEB_PLUGIN "Construire l'interface WebView" ${_cdp_web_default})

if(CDP_BUILD_WEB_PLUGIN)
    if(CDP_OS_LINUX AND NOT WEBKITGTK_FOUND)
        message(FATAL_ERROR "Interface WebView : installer libgtk-3-dev et libwebkit2gtk-4.1-dev")
    endif()

    include(FetchContent)
    set(WEBVIEW_WEBKITGTK_API "4.1" CACHE STRING "API WebKitGTK")
    foreach(_unused BUILD_TESTS BUILD_EXAMPLES BUILD_DOCS BUILD_SHARED_LIBRARY
                    BUILD_STATIC_LIBRARY BUILD_AMALGAMATION INSTALL_TARGETS
                    ENABLE_PACKAGING ENABLE_CHECKS)
        set(WEBVIEW_${_unused} OFF CACHE BOOL "")
    endforeach()
    FetchContent_Declare(webview
        GIT_REPOSITORY https://github.com/webview/webview
        GIT_TAG 0.12.0
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(webview)

    # Pont WebView commun aux deux appareils
    add_library(cdp_web_core STATIC plugins/common/web_core/web_bridge.cpp)
    set_target_properties(cdp_web_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(cdp_web_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cdp_web_core PRIVATE webview::core)
    target_link_libraries(cdp_web_core PUBLIC cdp_platform nlohmann_json::nlohmann_json)

    add_library(cdp_cd_web STATIC plugins/player_champagne_web/cd_web_appliance.cpp)
    set_target_properties(cdp_cd_web PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(cdp_cd_web PUBLIC
        cdp_web_core cdp_ui_core cdp_ui_services cdp_host cdp_audio)
    list(APPEND CDP_TARGETS cdp_cd_web)

    # Hôte 2D des deux appareils. Ne lie pas player_engine : il ne voit que
    # l'interface IPlayerEngine. Le nom du plugin est conservé pour le programme
    add_library(player_champagne_web MODULE plugins/host_web/web_host.cpp)
    target_link_libraries(player_champagne_web PRIVATE
        cdp_cd_web cdp_web_core cdp_host cdp_platform cdp_ui_shared Threads::Threads)
    # webview::core fournit ses réglages d'édition de liens
    target_link_libraries(player_champagne_web PRIVATE webview::core)
    if(CDP_BUILD_RADIO)
        add_library(cdp_radio_web_appliance STATIC
            plugins/radio_web/radio_web_appliance.cpp)
        set_target_properties(cdp_radio_web_appliance PROPERTIES POSITION_INDEPENDENT_CODE ON)
        target_link_libraries(cdp_radio_web_appliance PUBLIC
            cdp_radio_web cdp_web_core cdp_ui_services cdp_host)
        list(APPEND CDP_TARGETS cdp_radio_web_appliance)
        target_link_libraries(player_champagne_web PRIVATE cdp_radio_web_appliance)
        target_compile_definitions(player_champagne_web PRIVATE CDP_HAS_RADIO=1)
    else()
        target_compile_definitions(player_champagne_web PRIVATE CDP_HAS_RADIO=0)
    endif()
    if(CDP_WEBVIEW_DEVTOOLS)
        target_compile_definitions(player_champagne_web PRIVATE CDP_WEBVIEW_DEVTOOLS_ENABLED=1)
    else()
        target_compile_definitions(player_champagne_web PRIVATE CDP_WEBVIEW_DEVTOOLS_ENABLED=0)
    endif()
    set_target_properties(player_champagne_web PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
        PREFIX "")
    list(APPEND CDP_TARGETS player_champagne_web)

else()
    message(STATUS "Interface WebView : non construite")
endif()

# Fichiers des interfaces : page web, ressources graphiques et police générée.
# L'interface 3D lit elle aussi web/assets/ressources.json.
set(_web_source "${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne_web/web")
# Les mises en page et images viennent de ui/ (J2) ; la page web les lit sous leurs anciens noms
set(_ui_dir "${CMAKE_CURRENT_SOURCE_DIR}/ui")
file(GLOB _web_files CONFIGURE_DEPENDS "${_web_source}/*")
file(GLOB _web_assets CONFIGURE_DEPENDS "${_ui_dir}/*.png")
file(GLOB _web_messages CONFIGURE_DEPENDS "${_ui_dir}/messages/*.json")
set(_web_renamed
    "appareils/cd/standard.json=ressources.json"
    "appareils/cd/compact.json=ressources_compact.json")

if(CDP_BUILD_RADIO)
    list(APPEND _web_renamed
        "appareils/tuner/standard.json=webradio.json"
        "appareils/tuner/compact.json=webradio_compact.json")
    file(GLOB _radio_web_files CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/radio_web/web/*")
    list(APPEND _web_files ${_radio_web_files})
endif()
if(CDP_BUILD_USB)
    file(GLOB _usb_web_files CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/usb_web/web/*")
    list(APPEND _web_files ${_usb_web_files})
endif()
set(_web_rename_commands "")
foreach(_pair IN LISTS _web_renamed)
    string(REPLACE "=" ";" _parts "${_pair}")
    list(GET _parts 0 _from)
    list(GET _parts 1 _to)
    list(APPEND _web_rename_commands COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_ui_dir}/${_from}" "${CMAKE_BINARY_DIR}/web/assets/${_to}")
endforeach()
# Textures des finitions, demandées par les pages radio et USB
file(GLOB _web_textures CONFIGURE_DEPENDS "${_ui_dir}/images/textures/metal_brosse*.png")
add_custom_target(web_assets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/web/assets/textures"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_web_textures}
        "${CMAKE_BINARY_DIR}/web/assets/textures"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/web/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_web_files} "${CMAKE_BINARY_DIR}/web"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_web_assets} "${CMAKE_BINARY_DIR}/web/assets"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/web/assets/messages"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_web_messages} "${CMAKE_BINARY_DIR}/web/assets/messages"
    ${_web_rename_commands}
    COMMAND ${CMAKE_COMMAND}
        "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/ui/polices/matrice_5x7.json"
        "-DOUTPUT=${CMAKE_BINARY_DIR}/web/font5x7.js"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_font_js.cmake"
    COMMENT "Assemblage des ressources d'interface"
    VERBATIM)
if(TARGET player_champagne_web)
    add_dependencies(player_champagne_web web_assets)
endif()

# ============================================================================
# Plugin d'interface 3D natif (SDL3 + OpenGL ES 2.0)
# ============================================================================
if(CDP_BUILD_GLES_PLUGIN)
    include(cmake/gles_ui.cmake)
endif()

# ============================================================================
# Ancien plugin LCD framebuffer / SDL2 (optionnel)
# ============================================================================
if(CDP_BUILD_LEGACY_FB_PLUGIN)
    find_package(PNG REQUIRED)
    find_package(JPEG REQUIRED)
    find_package(ZLIB REQUIRED)

    add_library(player_champagne SHARED
        plugins/player_champagne/lcd_interface_plugin.cpp
        plugins/player_champagne/display_backend.cpp
        plugins/player_champagne/display_widget.cpp
    )
    target_link_libraries(player_champagne PRIVATE
        player_engine
        PNG::PNG
        JPEG::JPEG
        Threads::Threads
        CURL::libcurl
        ZLIB::ZLIB
        ${CMAKE_DL_LIBS}
    )
    target_include_directories(player_champagne PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne
    )
    set_target_properties(player_champagne PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
        PREFIX ""
    )
    list(APPEND CDP_TARGETS player_champagne)

    add_custom_target(regen_ressources
        COMMAND ${CMAKE_COMMAND} -E tar czf ressources.bin -- ressources
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne"
        COMMENT "Regenerate plugins/player_champagne/ressources.bin"
    )
endif()

# ============================================================================
# Main Executable
# ============================================================================
if(CDP_BUILD_CD)
add_executable(cdplayer main.cpp)
target_link_libraries(cdplayer PRIVATE player_engine cdp_display ${CMAKE_DL_LIBS})
target_include_directories(cdplayer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)
list(APPEND CDP_TARGETS cdplayer)
foreach(_ui player_champagne_web player_champagne_gles)
    if(TARGET ${_ui})
        add_dependencies(cdplayer ${_ui})
    endif()
endforeach()
endif()
if(CDP_OS_WINDOWS AND CDP_BUILD_CD)
    # Icône de l'exe, des raccourcis et de la fenêtre
    target_sources(cdplayer PRIVATE resources/icon/cdplat-in3d.rc)
    # En Release, pas de fenêtre de console ; main() reste le point d'entrée
    target_link_options(cdplayer PRIVATE
        "$<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS;/ENTRY:mainCRTStartup>")
endif()

if(CDP_BUILD_TESTS)
    cdp_add_test(test_toc)
    cdp_add_test(test_display_settings cdp_display)
    cdp_add_test(test_installer_display cdp_display)
    target_compile_definitions(test_installer_display PRIVATE
        CDP_TEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_source_switcher cdp_host)
    # Séparation des sources des deux appareils (règle 7 du cahier des charges
    # du tuner)
    add_test(NAME test_dependencies
        COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DGRAPH=${CMAKE_CURRENT_BINARY_DIR}/dependances.txt
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dependencies.cmake)

    # Logique d'interface, sans WebView
    cdp_add_test(test_text_utils cdp_ui_core)
    cdp_add_test(test_transport_leds)
    cdp_add_test(test_online_common cdp_online)
    cdp_add_test(test_runtime_log cdp_platform)
    # Matrice de traçabilité du lecteur USB à jour (exige Python 3)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/docs/traceability.md")
        add_test(NAME test_traceability
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_traceability.py --check)
    endif()
    cdp_add_test(test_ui_controller cdp_ui_core)
    cdp_add_test(test_cover_convert cdp_ui_services ${CDP_WEBP_LIBRARY})
    target_include_directories(test_cover_convert SYSTEM PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_compile_definitions(test_ui_controller PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json")
    if(CDP_BUILD_CD)
    cdp_add_test(test_discid player_engine)
    cdp_add_test(test_mb_parse player_engine)
    cdp_add_test(test_spectrum player_engine)
    cdp_add_test(test_read_ahead player_engine)
    # Sans lier player_engine : le lecteur de CD et la sortie audio sont simulés.
    # Seuls ses en-têtes et ceux de ses dépendances sont nécessaires
    find_package(Threads REQUIRED)
    cdp_add_test(test_audio_player Threads::Threads)
    target_sources(test_audio_player PRIVATE src/AudioPlayer.cpp)
    target_include_directories(test_audio_player PRIVATE
        $<TARGET_PROPERTY:player_engine,INCLUDE_DIRECTORIES>)
    if(TARGET FFTW3::fftw3)
        target_include_directories(test_audio_player PRIVATE
            $<TARGET_PROPERTY:FFTW3::fftw3,INTERFACE_INCLUDE_DIRECTORIES>)
    endif()
    cdp_add_test(test_cd_volume Threads::Threads)
    target_sources(test_cd_volume PRIVATE src/AudioPlayer.cpp)
    target_include_directories(test_cd_volume PRIVATE
        $<TARGET_PROPERTY:player_engine,INCLUDE_DIRECTORIES>)
    if(TARGET FFTW3::fftw3)
        target_include_directories(test_cd_volume PRIVATE
            $<TARGET_PROPERTY:FFTW3::fftw3,INTERFACE_INCLUDE_DIRECTORIES>)
    endif()
    foreach(_test test_discid test_mb_parse)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/src/sample.json")
    endforeach()
    endif()
endif()

# ============================================================================
# FFmpeg et décodage AAC (tuner et lecteur USB)
# ============================================================================
if(CDP_BUILD_RADIO OR CDP_BUILD_USB)
    include(cmake/media.cmake)
endif()

# ============================================================================
# Tuner de web radios
# ============================================================================
if(CDP_BUILD_RADIO)
    if(CDP_OS_WINDOWS)
        set(CDP_PROBE_INSTALL_DIR ".")
    else()
        set(CDP_PROBE_INSTALL_DIR "bin")
    endif()
    include(cmake/radio.cmake)
    if(CDP_BUILD_GLES_PLUGIN)
        include(cmake/radio_gles.cmake)
    endif()
endif()

# ============================================================================
# Lecteur USB
# ============================================================================
if(CDP_BUILD_USB)
    include(cmake/usb.cmake)
    if(CDP_BUILD_GLES_PLUGIN)
        include(cmake/usb_gles.cmake)
    endif()
endif()

# ============================================================================
# Interface unifiée à styles (les trois appareils sont nécessaires)
# ============================================================================
if(CDP_BUILD_RADIO AND CDP_BUILD_USB AND TARGET cdp_ui_core)
    include(cmake/style.cmake)
endif()

# ============================================================================
# Application Android : libmain.so chargée par SDLActivity
# ============================================================================
if(CDP_OS_ANDROID)
    include(cmake/android.cmake)
endif()

# ============================================================================
# Diagnostic du lecteur de CD (Linux et Windows)
# ============================================================================
if(CDP_BUILD_CD)
add_executable(cd_probe tools/cd_probe.cpp)
target_link_libraries(cd_probe PRIVATE player_engine)
list(APPEND CDP_TARGETS cd_probe)
endif()

# ============================================================================
# Outils Linux
# ============================================================================
if(CDP_BUILD_TOOLS AND CDP_OS_LINUX)
    add_executable(auto_pairing_test tools/auto_pairing_test.cpp)
    target_link_libraries(auto_pairing_test PRIVATE player_engine)
    target_include_directories(auto_pairing_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    list(APPEND CDP_TARGETS auto_pairing_test)
endif()

# Graphe des bibliothèques liées, relu par test_dependencies
function(cdp_link_closure target out)
    set(_seen "")
    set(_queue ${target})
    while(_queue)
        list(POP_FRONT _queue _current)
        if(NOT TARGET ${_current})
            continue()
        endif()
        get_target_property(_type ${_current} TYPE)
        set(_links "")
        get_target_property(_interface ${_current} INTERFACE_LINK_LIBRARIES)
        if(_interface)
            list(APPEND _links ${_interface})
        endif()
        if(NOT _type STREQUAL "INTERFACE_LIBRARY")
            get_target_property(_direct ${_current} LINK_LIBRARIES)
            if(_direct)
                list(APPEND _links ${_direct})
            endif()
        endif()
        foreach(_link IN LISTS _links)
            string(REGEX REPLACE "^\\$<LINK_ONLY:(.*)>$" "\\1" _link "${_link}")
            if(TARGET ${_link} AND NOT _link IN_LIST _seen)
                list(APPEND _seen ${_link})
                list(APPEND _queue ${_link})
            endif()
        endforeach()
    endwhile()
    set(${out} "${_seen}" PARENT_SCOPE)
endfunction()
set(_graph "")
get_property(_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(_target IN LISTS _all_targets)
    if(_target MATCHES "^cdp_|^player_")
        cdp_link_closure(${_target} _closure)
        string(REPLACE ";" " " _closure "${_closure}")
        string(APPEND _graph "${_target}: ${_closure}\n")
    endif()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dependances.txt" "${_graph}")

foreach(_target IN LISTS CDP_TARGETS)
    target_compile_options(${_target} PRIVATE ${CDP_WARNING_FLAGS})
endforeach()

# ============================================================================
# Installation et paquets
# ============================================================================
if(CDP_OS_WINDOWS)
    # Arborescence plate : cdplayer.exe, plugins\, web\ et les DLL
    set(CDP_INSTALL_BINDIR ".")
    set(CDP_INSTALL_PLUGINDIR "plugins")
    set(CDP_INSTALL_WEBDIR "web")
    set(CDP_INSTALL_PACKDIR ".")
else()
    set(CDP_INSTALL_BINDIR "bin")
    set(CDP_INSTALL_PLUGINDIR "lib/cdplat-in3d/plugins")
    set(CDP_INSTALL_WEBDIR "share/cdplat-in3d/web")
    set(CDP_INSTALL_PACKDIR "share/cdplat-in3d")
endif()

if(CDP_BUILD_CD)
    install(TARGETS cdplayer cd_probe RUNTIME DESTINATION ${CDP_INSTALL_BINDIR})
endif()
# Pack d'interface et son empreinte, à côté de l'exécutable (Windows) ou dans share/ (EF-PCK-10)
if(TARGET ui_pack)
    install(FILES "${CMAKE_BINARY_DIR}/interface.cdpack" "${CMAKE_BINARY_DIR}/interface.cdpack.sha256"
        DESTINATION ${CDP_INSTALL_PACKDIR})
endif()
if(TARGET player_champagne_web)
    install(TARGETS player_champagne_web
        LIBRARY DESTINATION ${CDP_INSTALL_PLUGINDIR}
        RUNTIME DESTINATION ${CDP_INSTALL_PLUGINDIR})
endif()
if(TARGET player_champagne_gles)
    install(TARGETS player_champagne_gles
        LIBRARY DESTINATION ${CDP_INSTALL_PLUGINDIR}
        RUNTIME DESTINATION ${CDP_INSTALL_PLUGINDIR})
    if(CDP_OS_WINDOWS)
        # ANGLE est chargé à l'exécution : invisible pour l'analyse des dépendances
        install(FILES ${CDP_ANGLE_DLLS} DESTINATION ".")
    endif()
endif()
# Interface unifiée et ses styles (à côté de l'exécutable sous Windows, dans share/ sous Linux)
if(TARGET interface_unifiee)
    install(TARGETS interface_unifiee
        LIBRARY DESTINATION ${CDP_INSTALL_PLUGINDIR}
        RUNTIME DESTINATION ${CDP_INSTALL_PLUGINDIR})
    install(DIRECTORY "${CMAKE_BINARY_DIR}/styles/" DESTINATION ${CDP_INSTALL_PACKDIR}/styles)
endif()
if(TARGET player_champagne_web OR TARGET player_champagne_gles)
    install(DIRECTORY "${CMAKE_BINARY_DIR}/web/" DESTINATION ${CDP_INSTALL_WEBDIR})
    if(CDP_OS_WINDOWS)
        set(_cdp_docdir ".")
    else()
        set(_cdp_docdir "share/doc/cdplat-in3d")
    endif()
    install(FILES THIRD_PARTY.md DESTINATION ${_cdp_docdir})
    # Notice de libwebp, exigée par sa licence quand la DLL est distribuée
    set(_cdp_webp_notice
        "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/share/libwebp/copyright")
    if(EXISTS "${_cdp_webp_notice}")
        install(FILES "${_cdp_webp_notice}" RENAME LICENSE-libwebp.txt
            DESTINATION ${_cdp_docdir})
    endif()
    # Licence de FFmpeg (LGPL), distribué sous Windows
    set(_cdp_ffmpeg_notice
        "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/share/ffmpeg/copyright")
    if(CDP_BUILD_RADIO AND EXISTS "${_cdp_ffmpeg_notice}")
        install(FILES "${_cdp_ffmpeg_notice}" RENAME LICENSE-FFmpeg.txt
            DESTINATION ${_cdp_docdir})
    endif()
    install(FILES third_party/dejavu/LICENSE.txt RENAME LICENSE-DejaVu.txt
        DESTINATION ${_cdp_docdir})
endif()

if(CDP_OS_WINDOWS)
    # Dépendances relevées dans les binaires eux-mêmes : les DLL indirectes
    # (zlib pour libcurl) échappent à TARGET_RUNTIME_DLLS
    set(_cdp_modules "")
    foreach(_ui player_champagne_web player_champagne_gles)
        if(TARGET ${_ui})
            list(APPEND _cdp_modules $<TARGET_FILE:${_ui}>)
        endif()
    endforeach()
    if(TARGET player_champagne_gles)
        # Dépendances propres aux DLL d'ANGLE
        list(APPEND _cdp_modules ${CDP_ANGLE_DLLS})
    endif()
    set(_cdp_probes "")
    if(TARGET webradio_probe)
        list(APPEND _cdp_probes $<TARGET_FILE:webradio_probe>)
    endif()
    if(TARGET usb_probe)
        list(APPEND _cdp_probes $<TARGET_FILE:usb_probe>)
    endif()
    install(CODE "
        file(GET_RUNTIME_DEPENDENCIES
            EXECUTABLES $<TARGET_FILE:cdplayer> $<TARGET_FILE:cd_probe> ${_cdp_probes}
            MODULES ${_cdp_modules}
            DIRECTORIES \"${CMAKE_BINARY_DIR}\" \"${CDP_ANGLE_DIR}\"
            RESOLVED_DEPENDENCIES_VAR _resolved
            UNRESOLVED_DEPENDENCIES_VAR _unresolved
            CONFLICTING_DEPENDENCIES_PREFIX _conflict
            # Le runtime Visual C++ est ajouté par InstallRequiredSystemLibraries
            PRE_EXCLUDE_REGEXES \"^api-ms-\" \"^ext-ms-\" \"^[Vv][Cc][Rr][Uu][Nn][Tt][Ii][Mm][Ee]\"
                \"^[Mm][Ss][Vv][Cc][Pp]\" \"^[Cc][Oo][Nn][Cc][Rr][Tt]\"
            POST_EXCLUDE_REGEXES \"[Ss]ystem32\" \"[Ww]in[Ss]x[Ss]\")
        # Même DLL à côté de l'exécutable et du plugin : une copie suffit
        foreach(_name IN LISTS _conflict_FILENAMES)
            list(GET _conflict_\${_name} 0 _first)
            list(APPEND _resolved \"\${_first}\")
        endforeach()
        if(_unresolved)
            message(FATAL_ERROR \"DLL introuvables : \${_unresolved}\")
        endif()
        foreach(_file IN LISTS _resolved)
            file(INSTALL DESTINATION \"\${CMAKE_INSTALL_PREFIX}\" TYPE SHARED_LIBRARY FILES \"\${_file}\")
        endforeach()
    ")
    # Runtime Visual C++ pour un poste sans Visual Studio
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
    include(InstallRequiredSystemLibraries)
    install(FILES lanceur.ps1 DESTINATION ".")
    set(CPACK_GENERATOR ZIP)
else()
    install(PROGRAMS lanceur-package.sh DESTINATION ${CDP_INSTALL_BINDIR} RENAME cdplayer-launch)
    set(CPACK_GENERATOR TGZ)
endif()
set(CPACK_PACKAGE_NAME "cdplat-in3d")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
include(CPack)

