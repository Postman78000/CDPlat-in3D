cmake_minimum_required(VERSION 3.16)
project(cd_player_plugin_architecture LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Debug option
option(ENABLE_DEBUG "Enable debug console output" ON)
if(ENABLE_DEBUG)
    add_compile_definitions(DEBUG_ENABLED)
    message(STATUS "Debug output: ENABLED")
else()
    message(STATUS "Debug output: DISABLED")
endif()

# Find required libraries
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(Threads REQUIRED)
find_package(ALSA REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)

# Find FFTW3 for spectrum analyzer
find_library(FFTW3_LIB fftw3 REQUIRED)
if(NOT FFTW3_LIB)
    message(FATAL_ERROR "FFTW3 library not found. Install with: sudo apt-get install libfftw3-dev")
endif()

# Some environments expose only versioned SONAME files (e.g. libcdio.so.19)
# without development symlinks (libcdio.so). Keep lookup robust for cross-builds.
find_library(CDIO_LIB
    NAMES cdio libcdio.so.19 libcdio.so
    REQUIRED
)
find_library(CDIO_CDDA_LIB
    NAMES cdio_cdda libcdio_cdda.so.2 libcdio_cdda.so
    REQUIRED
)
find_library(CDIO_PARANOIA_LIB
    NAMES cdio_paranoia libcdio_paranoia.so.2 libcdio_paranoia.so
    REQUIRED
)

# Find gpiod library for IR remote control
find_library(GPIOD_LIB gpiod)
if(GPIOD_LIB)
    message(STATUS "libgpiod found: ${GPIOD_LIB}")
else()
    message(WARNING "libgpiod not found. IR remote control will be disabled. Install with: sudo apt-get install libgpiod-dev")
endif()
find_library(BLUETOOTH_LIB bluetooth)
if(BLUETOOTH_LIB)
    message(STATUS "BlueZ library found: ${BLUETOOTH_LIB}")
else()
    message(WARNING "BlueZ library (libbluetooth) not found. RFCOMM SPP server will be built in fallback mode.")
endif()

# Find MusicBrainz libraries
find_package(PkgConfig REQUIRED)
pkg_check_modules(MUSICBRAINZ REQUIRED libmusicbrainz5>=5.1.0)
pkg_check_modules(DISCID REQUIRED libdiscid>=0.6.0)
pkg_check_modules(COVERART REQUIRED libcoverart>=1.0.0)

# Find CURL for HTTP downloads
find_package(CURL REQUIRED)

# Add MusicBrainz include directories
include_directories(${MUSICBRAINZ_INCLUDE_DIRS})
include_directories(${DISCID_INCLUDE_DIRS})
include_directories(${COVERART_INCLUDE_DIRS})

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
    src/ir_remote_handler.cpp
)

# Enable Position Independent Code for linking with shared libraries
set_target_properties(player_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(player_engine PUBLIC
    Threads::Threads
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

if(BLUETOOTH_LIB)
    target_link_libraries(player_engine PUBLIC ${BLUETOOTH_LIB})
endif()

if(GPIOD_LIB)
    target_link_libraries(player_engine PUBLIC ${GPIOD_LIB})
    add_compile_definitions(HAVE_GPIOD)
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

# ============================================================================
# LCD Interface Plugin (shared library)
# ============================================================================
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
    dl
)

target_include_directories(player_champagne PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne
)

# Output to plugins directory
set_target_properties(player_champagne PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    PREFIX ""
)

# ============================================================================
# Resources Bundle Regeneration
# ============================================================================
add_custom_target(regen_ressources
    COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/regenerate_ressources.sh"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Regenerate plugins/player_champagne/ressources.bin"
)

# ============================================================================
# Main Executable
# ============================================================================
add_executable(cdplayer
    main.cpp
)

target_link_libraries(cdplayer PRIVATE
    player_engine
    dl
)

target_include_directories(cdplayer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)

# ============================================================================
# Plugin Test Harness (mock cdplayer)
# ============================================================================
add_executable(plugin_harness
    tests/plugin_harness.cpp
)

target_link_libraries(plugin_harness PRIVATE
    dl
)

target_include_directories(plugin_harness PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)

# ============================================================================
# Bluetooth Auto Pairing Test Utility
# ============================================================================
add_executable(auto_pairing_test
    tools/auto_pairing_test.cpp
)

target_link_libraries(auto_pairing_test PRIVATE
    player_engine
)

target_include_directories(auto_pairing_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Compiler flags
if(MSVC)
    target_compile_options(cdplayer PRIVATE /W4 /permissive-)
    target_compile_options(player_engine PRIVATE /W4 /permissive-)
    target_compile_options(player_champagne PRIVATE /W4 /permissive-)
    target_compile_options(plugin_harness PRIVATE /W4 /permissive-)
else()
    target_compile_options(cdplayer PRIVATE -Wall -Wextra -O2)
    target_compile_options(player_engine PRIVATE -Wall -Wextra -O2)
    target_compile_options(player_champagne PRIVATE -Wall -Wextra -O2)
    target_compile_options(plugin_harness PRIVATE -Wall -Wextra -O2)
    target_compile_options(auto_pairing_test PRIVATE -Wall -Wextra -O2)
endif()
