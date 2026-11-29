cmake_minimum_required(VERSION 3.21)
project(interface_lcd VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# exe et plugins doivent partager le même CRT dynamique (objets std:: à travers la frontière)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

if(WIN32)
    set(CDP_OS_WINDOWS TRUE)
    set(CDP_OS_LINUX FALSE)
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
option(CDP_BUILD_TESTS "Construire le harness et les tests" ON)
option(CDP_BUILD_TOOLS "Construire les outils (Linux)" ${CDP_OS_LINUX})
option(CDP_WEBVIEW_DEVTOOLS "Outils de développement de la WebView" OFF)

set(CDP_UI "WEBVIEW" CACHE STRING "Technologie d'interface")
set_property(CACHE CDP_UI PROPERTY STRINGS WEBVIEW)

if(CDP_OS_LINUX)
    set(_cdp_cd_default LIBCDIO)
    set(_cdp_audio_default ALSA)
else()
    set(_cdp_cd_default WIN32)
    set(_cdp_audio_default MINIAUDIO)
endif()
set(CDP_CD_BACKEND "${_cdp_cd_default}" CACHE STRING "LIBCDIO ou WIN32")
set(CDP_AUDIO_BACKEND "${_cdp_audio_default}" CACHE STRING "ALSA ou MINIAUDIO")
set_property(CACHE CDP_CD_BACKEND PROPERTY STRINGS LIBCDIO WIN32)
set_property(CACHE CDP_AUDIO_BACKEND PROPERTY STRINGS ALSA MINIAUDIO)

if(NOT CDP_UI STREQUAL "WEBVIEW")
    message(FATAL_ERROR "CDP_UI=${CDP_UI} invalide (seule valeur : WEBVIEW)")
endif()
if(NOT CDP_CD_BACKEND MATCHES "^(LIBCDIO|WIN32)$")
    message(FATAL_ERROR "CDP_CD_BACKEND=${CDP_CD_BACKEND} invalide")
endif()
if(NOT CDP_AUDIO_BACKEND MATCHES "^(ALSA|MINIAUDIO)$")
    message(FATAL_ERROR "CDP_AUDIO_BACKEND=${CDP_AUDIO_BACKEND} invalide")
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

# Macros toujours définies à 0 ou 1
function(cdp_bool out)
    if(${ARGN})
        set(${out} 1 PARENT_SCOPE)
    else()
        set(${out} 0 PARENT_SCOPE)
    endif()
endfunction()
cdp_bool(_cd_libcdio CDP_CD_BACKEND STREQUAL "LIBCDIO")
cdp_bool(_cd_win32 CDP_CD_BACKEND STREQUAL "WIN32")
cdp_bool(_audio_alsa CDP_AUDIO_BACKEND STREQUAL "ALSA")
cdp_bool(_audio_mini CDP_AUDIO_BACKEND STREQUAL "MINIAUDIO")
add_compile_definitions(
    CDP_CD_LIBCDIO=${_cd_libcdio}
    CDP_CD_WIN32=${_cd_win32}
    CDP_AUDIO_ALSA=${_audio_alsa}
    CDP_AUDIO_MINIAUDIO=${_audio_mini}
)

# ============================================================================
# Windows : le portage du moteur arrive en phase P2
# ============================================================================
if(CDP_OS_WINDOWS)
    message(WARNING "Windows : aucune cible n'est encore construite (portage du moteur en phase P2).")
    return()
endif()

# ============================================================================
# Dépendances Linux
# ============================================================================
find_package(Threads REQUIRED)
find_package(ALSA REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(nlohmann_json 3.11 CONFIG REQUIRED)

find_library(FFTW3_LIB fftw3 REQUIRED)

# Some environments expose only versioned SONAME files (e.g. libcdio.so.19)
# without development symlinks (libcdio.so). Keep lookup robust for cross-builds.
find_library(CDIO_LIB NAMES cdio libcdio.so.19 libcdio.so REQUIRED)
find_library(CDIO_CDDA_LIB NAMES cdio_cdda libcdio_cdda.so.2 libcdio_cdda.so REQUIRED)
find_library(CDIO_PARANOIA_LIB NAMES cdio_paranoia libcdio_paranoia.so.2 libcdio_paranoia.so REQUIRED)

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
message(STATUS "IR GPIO: ${CDP_WITH_IR_GPIO} ; Bluetooth: ${CDP_WITH_BLUETOOTH}")

find_package(PkgConfig REQUIRED)
pkg_check_modules(MUSICBRAINZ REQUIRED libmusicbrainz5>=5.1.0)
pkg_check_modules(DISCID REQUIRED libdiscid>=0.6.0)
pkg_check_modules(COVERART REQUIRED libcoverart>=1.0.0)

# ============================================================================
# Core Player Engine (static library)
# ============================================================================
add_library(player_engine STATIC
    core/player_engine.cpp
    core/audio_spectrum_analyzer.cpp
    core/spectrum_lcd_adapter.cpp
    src/CDDrive.cpp
    src/AudioOutput.cpp
    src/AudioPlayer.cpp
    src/MusicBrainzClient.cpp
    src/BluetoothSppServer.cpp
    src/BluetoothHidHostListener.cpp
    src/BluetoothManager.cpp
)

set_target_properties(player_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(player_engine PUBLIC
    Threads::Threads
    nlohmann_json::nlohmann_json
    ${ALSA_LIBRARIES}
    ${CDIO_LIB}
    ${CDIO_CDDA_LIB}
    ${CDIO_PARANOIA_LIB}
    ${FFTW3_LIB}
    OpenSSL::SSL
    OpenSSL::Crypto
    ${MUSICBRAINZ_LIBRARIES}
    ${DISCID_LIBRARIES}
    ${COVERART_LIBRARIES}
)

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
    ${ALSA_INCLUDE_DIRS}
    ${MUSICBRAINZ_INCLUDE_DIRS}
    ${DISCID_INCLUDE_DIRS}
    ${COVERART_INCLUDE_DIRS}
)

set(CDP_TARGETS player_engine)

# ============================================================================
# Ancien plugin LCD framebuffer / SDL2 (optionnel)
# ============================================================================
if(CDP_BUILD_LEGACY_FB_PLUGIN)
    find_package(PNG REQUIRED)
    find_package(JPEG REQUIRED)
    find_package(ZLIB REQUIRED)
    find_package(CURL REQUIRED)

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
add_executable(cdplayer main.cpp)
target_link_libraries(cdplayer PRIVATE player_engine ${CMAKE_DL_LIBS})
target_include_directories(cdplayer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)
list(APPEND CDP_TARGETS cdplayer)

# ============================================================================
# Tests
# ============================================================================
if(CDP_BUILD_TESTS)
    enable_testing()
    add_executable(plugin_harness tests/plugin_harness.cpp)
    target_link_libraries(plugin_harness PRIVATE ${CMAKE_DL_LIBS})
    target_include_directories(plugin_harness PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/core
    )
    list(APPEND CDP_TARGETS plugin_harness)
endif()

# ============================================================================
# Outils Linux
# ============================================================================
if(CDP_BUILD_TOOLS)
    add_executable(auto_pairing_test tools/auto_pairing_test.cpp)
    target_link_libraries(auto_pairing_test PRIVATE player_engine)
    target_include_directories(auto_pairing_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    list(APPEND CDP_TARGETS auto_pairing_test)
endif()

foreach(_target IN LISTS CDP_TARGETS)
    target_compile_options(${_target} PRIVATE -Wall -Wextra -O2)
endforeach()
