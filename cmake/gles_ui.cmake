# Interface 3D native (docs/CDC_migration_interface_3D.md)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_GLES_PLUGIN est actif.

set(_gles "${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne_gles")
set(_third "${CMAKE_CURRENT_SOURCE_DIR}/third_party")

# ---------------------------------------------------------------- dépendances
# SDL3 : paquet du système ou de vcpkg, sinon compilation depuis les sources (§1.6)
find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
    message(STATUS "SDL3 introuvable : compilation depuis les sources")
    include(FetchContent)
    set(SDL_SHARED ON CACHE BOOL "")
    set(SDL_STATIC OFF CACHE BOOL "")
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL
        GIT_TAG release-3.2.10
        GIT_SHALLOW TRUE)
    # Les chaînes de compilation croisée testent le compilateur sans édition de
    # liens ; SDL doit interroger l'éditeur de liens
    set(_cdp_try_compile ${CMAKE_TRY_COMPILE_TARGET_TYPE})
    set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
    FetchContent_MakeAvailable(SDL3)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE ${_cdp_try_compile})
    set(CDP_BUNDLED_SDL3 ON)
endif()

# GLM (MIT) : en-têtes seuls, communs à toutes les architectures : en compilation
# croisée, ils sont aussi cherchés hors de la racine de la cible
find_path(CDP_GLM_INCLUDE_DIR glm/glm.hpp CMAKE_FIND_ROOT_PATH_BOTH)
if(NOT CDP_GLM_INCLUDE_DIR)
    message(FATAL_ERROR "Interface 3D : GLM introuvable (libglm-dev), ou -DCDP_BUILD_GLES_PLUGIN=OFF")
endif()

# En-têtes Khronos d'OpenGL ES 2.0 (libgles-dev, ou ceux d'ANGLE sous Windows).
# Aucune bibliothèque GL n'est liée : les fonctions sont chargées à l'exécution.
find_path(CDP_GLES_INCLUDE_DIR GLES2/gl2.h CMAKE_FIND_ROOT_PATH_BOTH)
if(NOT CDP_GLES_INCLUDE_DIR)
    message(FATAL_ERROR "Interface 3D : GLES2/gl2.h introuvable (libgles-dev), ou -DCDP_BUILD_GLES_PLUGIN=OFF")
endif()

# ANGLE : OpenGL ES traduit en Direct3D 11, chargé par SDL à l'exécution
set(CDP_ANGLE_DIR "")
set(CDP_ANGLE_DLLS "")
if(CDP_OS_WINDOWS)
    set(_vcpkg_root "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(CDP_ANGLE_DIR "${_vcpkg_root}/debug/bin")
    else()
        set(CDP_ANGLE_DIR "${_vcpkg_root}/bin")
    endif()
    foreach(_dll libEGL.dll libGLESv2.dll)
        if(NOT EXISTS "${CDP_ANGLE_DIR}/${_dll}")
            message(FATAL_ERROR "ANGLE : ${CDP_ANGLE_DIR}/${_dll} introuvable")
        endif()
        list(APPEND CDP_ANGLE_DLLS "${CDP_ANGLE_DIR}/${_dll}")
    endforeach()
endif()

# Shaders et police des popups embarqués dans le binaire
set(_generated "${CMAKE_CURRENT_BINARY_DIR}/gles_generated")
file(GLOB _shaders CONFIGURE_DEPENDS "${_gles}/shaders/*.vert" "${_gles}/shaders/*.frag")
set(_font "${_third}/dejavu/DejaVuSansMono.ttf")
add_custom_command(
    OUTPUT "${_generated}/embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_generated}"
    COMMAND ${CMAKE_COMMAND}
        "-DSHADER_DIR=${_gles}/shaders" "-DFONT=${_font}" "-DOUTPUT=${_generated}/embedded.h"
        -P "${_gles}/shaders/embed.cmake"
    DEPENDS ${_shaders} "${_font}" "${_gles}/shaders/embed.cmake"
    COMMENT "Intégration des shaders et de la police"
    VERBATIM)

# ---------------------------------------------------------------- cibles
# Cœur sans GPU : mise en page, géométrie, textures, contacts, animations
add_library(cdp_gles_core STATIC
    ${_gles}/core/anim.cpp
    ${_gles}/core/animator.cpp
    ${_gles}/core/camera.cpp
    ${_gles}/core/cd_tray.cpp
    ${_gles}/core/finish.cpp
    ${_gles}/core/geometry.cpp
    ${_gles}/core/interaction.cpp
    ${_gles}/core/keymap.cpp
    ${_gles}/core/player_sequence.cpp
    ${_gles}/core/popup_layout.cpp
    ${_gles}/core/quality.cpp
    ${_gles}/core/scene_config.cpp
    ${_gles}/core/surface.cpp
    ${_gles}/core/texgen.cpp
    ${_gles}/core/view_state.cpp)
target_include_directories(cdp_gles_core PUBLIC ${_gles})
target_include_directories(cdp_gles_core SYSTEM PUBLIC
    ${CDP_GLM_INCLUDE_DIR} ${_third}/earcut ${_third}/stb)
target_link_libraries(cdp_gles_core PUBLIC cdp_ui_core SDL3::Headers)

add_library(cdp_gles_render STATIC
    ${_gles}/render/gfx.cpp
    ${_gles}/render/gl.cpp
    ${_gles}/render/gl_window.cpp
    ${_gles}/render/scene.cpp
    "${_generated}/embedded.h")
target_include_directories(cdp_gles_render PRIVATE "${_generated}")
target_include_directories(cdp_gles_render SYSTEM PUBLIC ${CDP_GLES_INCLUDE_DIR})
target_link_libraries(cdp_gles_render PUBLIC cdp_gles_core SDL3::SDL3)

# Ne lie pas player_engine : le plugin ne voit que l'interface IPlayerEngine
add_library(player_champagne_gles MODULE ${_gles}/gles_plugin.cpp)
target_link_libraries(player_champagne_gles PRIVATE
    cdp_gles_render cdp_ui_services cdp_ui_core cdp_platform Threads::Threads)
set_target_properties(player_champagne_gles PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    PREFIX "")
add_dependencies(player_champagne_gles web_assets)

foreach(_target cdp_gles_core cdp_gles_render player_champagne_gles)
    set_target_properties(${_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    list(APPEND CDP_TARGETS ${_target})
endforeach()

# SDL3 compilée ici : livrée dans le paquet, à côté du dossier des plugins
if(CDP_BUNDLED_SDL3 AND CDP_OS_LINUX)
    set_target_properties(player_champagne_gles PROPERTIES INSTALL_RPATH "$ORIGIN/..")
    install(FILES $<TARGET_FILE:SDL3::SDL3>
        DESTINATION lib/cdplat-in3d RENAME libSDL3.so.0)
endif()
if(CDP_OS_LINUX)
    # Affichage direct DRM/KMS : service fourni mais non activé (§7.6)
    install(FILES resources/systemd/cdplat-in3d-kms.service DESTINATION lib/systemd/system)
endif()

# SDL cherche libEGL.dll et libGLESv2.dll à côté de l'exécutable
if(CDP_OS_WINDOWS)
    add_custom_command(TARGET player_champagne_gles POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CDP_ANGLE_DLLS}
            "$<TARGET_FILE:SDL3::SDL3>" "${CMAKE_BINARY_DIR}"
        VERBATIM)
endif()

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    foreach(_test test_scene3d_config test_geometry test_picking test_lcd_matrix test_anim
                  test_keymap test_quality test_cd_tray test_finish test_player_sequence)
        cdp_add_test(${_test} cdp_gles_core cdp_ui_core)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne/ressources/ressources.json"
            CDP_TEST_TEXTURES="${CMAKE_CURRENT_SOURCE_DIR}/resources/images")
    endforeach()

    # Plugin chargé comme par cdplayer, événements SDL injectés
    add_executable(test_gles_plugin tests/test_gles_plugin.cpp)
    target_link_libraries(test_gles_plugin PRIVATE
        cdp_gles_core cdp_platform SDL3::SDL3 Threads::Threads)
    target_compile_options(test_gles_plugin PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_gles_plugin PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne/ressources/ressources.json")
    add_dependencies(test_gles_plugin player_champagne_gles)
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_gles_plugin
                 COMMAND test_gles_plugin $<TARGET_FILE:player_champagne_gles>)
        set_tests_properties(test_gles_plugin PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90
            ENVIRONMENT "CDPLAT_IN3D_WEBROOT=${CMAKE_BINARY_DIR}/web")
    endif()

    # Rendu comparé à des images de référence ; ignoré sans contexte OpenGL ES
    add_executable(test_gles_render tests/test_gles_render.cpp)
    target_link_libraries(test_gles_render PRIVATE cdp_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_gles_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_gles_render PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne/ressources/ressources.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/3d"
        CDP_TEST_TEXTURES="${CMAKE_CURRENT_SOURCE_DIR}/resources/images")
    add_dependencies(test_gles_render player_champagne_gles)
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_gles_render COMMAND test_gles_render
                 --output "${CMAKE_BINARY_DIR}/gles_captures")
        set_tests_properties(test_gles_render PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
