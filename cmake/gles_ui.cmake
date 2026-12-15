# Interface 3D native (docs/CDC_migration_interface_3D.md)
# Inclus par le CMakeLists.txt racine quand CDP_BUILD_GLES_PLUGIN est actif.

set(_gles "${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne_gles")
# Socle 3D commun aux appareils (docs/CDC_tuner_webradio_3D.md §8.2)
set(_common "${CMAKE_CURRENT_SOURCE_DIR}/plugins/common")
set(_core "${_common}/gles_core")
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

# Shaders embarqués dans le binaire (la police et les images viennent du pack d'interface)
set(_generated "${CMAKE_CURRENT_BINARY_DIR}/gles_generated")
file(GLOB _shaders CONFIGURE_DEPENDS "${_core}/shaders/*.vert" "${_core}/shaders/*.frag")
add_custom_command(
    OUTPUT "${_generated}/embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_generated}"
    COMMAND ${CMAKE_COMMAND}
        "-DSHADER_DIR=${_core}/shaders" "-DOUTPUT=${_generated}/embedded.h"
        -P "${_core}/shaders/embed.cmake"
    DEPENDS ${_shaders} "${_core}/shaders/embed.cmake"
    COMMENT "Intégration des shaders"
    VERBATIM)

# ---------------------------------------------------------------- cibles
# Socle commun : caméra, géométrie, textures, textes, animations, séquence,
# fenêtre et objets OpenGL ES, shaders. Il ne voit aucune source d'un appareil :
# ni leurs dossiers d'en-têtes, ni leur logique d'interface
add_library(cdp_gles_core STATIC
    ${_core}/anim.cpp
    ${_core}/camera.cpp
    ${_core}/eq_overlay.cpp
    ${_core}/feet.cpp
    ${_core}/finish.cpp
    ${_core}/geometry.cpp
    ${_core}/gfx.cpp
    ${_core}/gl.cpp
    ${_core}/gl_window.cpp
    ${_core}/keymap.cpp
    ${_core}/painter.cpp
    ${_core}/player_sequence.cpp
    ${_core}/quality.cpp
    ${_core}/stack.cpp
    ${_core}/surface.cpp
    ${_core}/texgen.cpp
    ${_core}/theme.cpp
    ${_core}/theme_overlay.cpp
    ${_core}/ui_assets.cpp
    ${_core}/ui_settings.cpp
    "${_generated}/embedded.h")
target_include_directories(cdp_gles_core PUBLIC ${_common} "${_generated}")
target_include_directories(cdp_gles_core SYSTEM PUBLIC
    ${CDP_GLM_INCLUDE_DIR} ${CDP_GLES_INCLUDE_DIR} ${_third}/earcut ${_third}/stb)
target_link_libraries(cdp_gles_core PUBLIC cdp_platform cdp_ui_shared SDL3::SDL3)

# Lecteur de CD, sans GPU : mise en page, façade, tiroir, contacts, animations
add_library(cdp_cd_gles_core STATIC
    ${_gles}/core/animator.cpp
    ${_gles}/core/cd_tray.cpp
    ${_gles}/core/facade.cpp
    ${_gles}/core/interaction.cpp
    ${_gles}/core/popup_layout.cpp
    ${_gles}/core/scene_config.cpp
    ${_gles}/core/view_state.cpp)
target_include_directories(cdp_cd_gles_core PUBLIC ${_gles})
target_link_libraries(cdp_cd_gles_core PUBLIC cdp_gles_core cdp_ui_core cdp_display)

# Dessin de la façade du lecteur de CD
add_library(cdp_cd_gles_render STATIC
    ${_gles}/render/scene.cpp)
target_link_libraries(cdp_cd_gles_render PUBLIC cdp_cd_gles_core)

# Lecteur de CD dans l'hôte 3D
add_library(cdp_cd_appliance STATIC ${_gles}/cd_appliance.cpp)
target_link_libraries(cdp_cd_appliance PUBLIC
    cdp_cd_gles_render cdp_ui_services cdp_ui_core cdp_host cdp_platform cdp_ui_shared cdp_audio)
target_include_directories(cdp_cd_appliance PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Hôte 3D des deux appareils. Ne lie pas player_engine : il ne voit que
# l'interface IPlayerEngine. Le nom du plugin est conservé pour le programme
# Android : liaison statique dans libmain.so (cmake/android.cmake), pas de plugin à charger
if(CDP_OS_ANDROID)
    set(_cdp_host_type STATIC)
else()
    set(_cdp_host_type MODULE)
endif()
add_library(player_champagne_gles ${_cdp_host_type}
    "${CMAKE_CURRENT_SOURCE_DIR}/plugins/host_gles/gles_host.cpp")
target_link_libraries(player_champagne_gles PRIVATE
    cdp_cd_appliance cdp_host cdp_platform Threads::Threads)
if(CDP_BUILD_RADIO)
    # Cibles définies par cmake/radio_gles.cmake
    target_link_libraries(player_champagne_gles PRIVATE cdp_radio_appliance)
    target_compile_definitions(player_champagne_gles PRIVATE CDP_HAS_RADIO=1)
else()
    target_compile_definitions(player_champagne_gles PRIVATE CDP_HAS_RADIO=0)
endif()
if(CDP_BUILD_USB)
    # Cibles définies par cmake/usb_gles.cmake
    target_link_libraries(player_champagne_gles PRIVATE cdp_usb_appliance)
    target_compile_definitions(player_champagne_gles PRIVATE CDP_HAS_USB=1)
else()
    target_compile_definitions(player_champagne_gles PRIVATE CDP_HAS_USB=0)
endif()
set_target_properties(player_champagne_gles PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    PREFIX "")
add_dependencies(player_champagne_gles web_assets)

foreach(_target cdp_gles_core cdp_cd_gles_core cdp_cd_gles_render cdp_cd_appliance
                player_champagne_gles)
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
                  test_keymap test_quality test_cd_tray test_finish test_player_sequence
                  test_stack_sequence test_format_baseline test_compact_layout)
        cdp_add_test(${_test} cdp_cd_gles_core cdp_ui_core)
        target_compile_definitions(${_test} PRIVATE
            CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json"
            CDP_TEST_TEXTURES="images/textures"
            CDP_TEST_TEXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/ui/images/textures"
            CDP_TEST_LAYOUT_COMPACT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/compact.json")
    endforeach()

    cdp_add_test(test_ui_textures cdp_gles_core)
    cdp_add_test(test_theme cdp_gles_core)
    if(CDP_BUILD_RADIO AND CDP_BUILD_USB)
        cdp_add_test(test_ui_settings cdp_cd_gles_core cdp_radio_surface cdp_usb_surface)
    endif()
    cdp_add_test(test_ui_messages cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_messages PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_ui_journal cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_journal PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_ui_reload cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_reload PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_no_hardcoded_ui)
    target_compile_definitions(test_no_hardcoded_ui PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

    # Plugin chargé comme par cdplayer, événements SDL injectés
    add_executable(test_gles_plugin tests/test_gles_plugin.cpp)
    target_link_libraries(test_gles_plugin PRIVATE
        cdp_cd_gles_core cdp_platform SDL3::SDL3 Threads::Threads)
    target_compile_options(test_gles_plugin PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_gles_plugin PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json"
        CDP_TEST_HAS_RADIO=$<BOOL:${CDP_BUILD_RADIO}>)
    add_dependencies(test_gles_plugin player_champagne_gles)
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_gles_plugin
                 COMMAND test_gles_plugin $<TARGET_FILE:player_champagne_gles>)
        set_tests_properties(test_gles_plugin PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 150
            ENVIRONMENT "CDPLAT_IN3D_WEBROOT=${CMAKE_BINARY_DIR}/web;CDPLAT_IN3D_SYSTEM_VOLUME=0")
    endif()

    # Lecteur de CD compact (1920x300), main droite et main gauche
    add_executable(test_compact_render tests/test_compact_render.cpp)
    target_link_libraries(test_compact_render PRIVATE cdp_cd_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_compact_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_compact_render PRIVATE
        CDP_TEST_LAYOUT_COMPACT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/compact.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/compact"
        CDP_TEST_TEXTURES="images/textures")
    add_dependencies(test_compact_render player_champagne_gles)   # DLL d'ANGLE
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_compact_render COMMAND test_compact_render
                 --output "${CMAKE_BINARY_DIR}/compact_captures")
        set_tests_properties(test_compact_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Fenêtre de l'égaliseur : rendu pour les trois afficheurs, deux formats
    add_executable(test_eq_overlay tests/test_eq_overlay.cpp)
    target_link_libraries(test_eq_overlay PRIVATE cdp_gles_core cdp_platform)
    target_compile_options(test_eq_overlay PRIVATE ${CDP_WARNING_FLAGS})
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_eq_overlay COMMAND test_eq_overlay
                 --output "${CMAKE_BINARY_DIR}/eq_captures")
        set_tests_properties(test_eq_overlay PROPERTIES SKIP_RETURN_CODE 77)
    endif()

    # Rendu comparé à des images de référence ; ignoré sans contexte OpenGL ES
    add_executable(test_gles_render tests/test_gles_render.cpp)
    target_link_libraries(test_gles_render PRIVATE cdp_cd_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_gles_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_gles_render PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/3d"
        CDP_TEST_TEXTURES="images/textures")
    add_dependencies(test_gles_render player_champagne_gles)
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_gles_render COMMAND test_gles_render
                 --output "${CMAKE_BINARY_DIR}/gles_captures")
        set_tests_properties(test_gles_render PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()

# Outil d'export des images d'apparence (jalon J3) : produit ui/images/{textures,effets,icones}.
# Isolé du build courant (J8) : les images sont dans ui/ et l'outil ne sert plus qu'à les régénérer
option(CDP_BUILD_EXPORT_TOOLS "Compiler tools/export_textures (régénération des images de ui/)" OFF)
if(CDP_BUILD_EXPORT_TOOLS)
    add_executable(export_textures ${CMAKE_CURRENT_SOURCE_DIR}/tools/export_textures.cpp)
    target_link_libraries(export_textures PRIVATE cdp_gles_core)
    target_compile_options(export_textures PRIVATE ${CDP_WARNING_FLAGS})

    # Export des éléments 2D de l'interface 3D (images de fond, touches, volume, popups) pour
    # l'interface 2D en framebuffer du Raspberry Pi. Outil de développement : jamais installé.
    # Il rend la façade avec le vrai moteur de rendu, hors écran (contexte OpenGL ES 2.0 requis).
    if(TARGET cdp_cd_gles_render)
        add_executable(export_2d ${CMAKE_CURRENT_SOURCE_DIR}/tools/export_2d.cpp)
        target_link_libraries(export_2d PRIVATE cdp_cd_gles_render cdp_ui_core cdp_platform)
        target_compile_options(export_2d PRIVATE ${CDP_WARNING_FLAGS})
        add_dependencies(export_2d player_champagne_gles)
        # Recompose la façade à partir des images exportées et la compare au rendu 3D (écart moyen
        # borné) ; ignoré sans contexte OpenGL ES 2.0 (code 77)
        if(CDP_BUILD_TESTS AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
            add_test(NAME test_export_2d
                     COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui"
                             --sortie "${CMAKE_BINARY_DIR}/export_2d_test"
                             --rapport 16x9 --definition petit --verifier)
            set_tests_properties(test_export_2d PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endif()
endif()
