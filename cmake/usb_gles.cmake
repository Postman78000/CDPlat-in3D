# Façade 3D du lecteur USB (docs/Cahier des charges — Lecteur USB dématérialisé.md §9)
# Inclus quand le lecteur USB et l'interface 3D sont construits.

set(_ugles "${CMAKE_CURRENT_SOURCE_DIR}/plugins/usb_gles")

add_library(cdp_usb_gles_render STATIC ${_ugles}/render/usb_scene.cpp)
target_include_directories(cdp_usb_gles_render PUBLIC ${_ugles})
target_link_libraries(cdp_usb_gles_render PUBLIC cdp_gles_core cdp_usb_surface)

# Le lecteur USB dans l'hôte 3D
add_library(cdp_usb_appliance STATIC ${_ugles}/usb_appliance.cpp)
target_link_libraries(cdp_usb_appliance PUBLIC cdp_usb_gles_render cdp_host)

foreach(_target cdp_usb_gles_render cdp_usb_appliance)
    set_target_properties(${_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(${_target} PRIVATE ${CDP_WARNING_FLAGS})
    list(APPEND CDP_TARGETS ${_target})
endforeach()

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    # Rendu comparé à des images de référence ; ignoré sans contexte OpenGL ES
    add_executable(test_usb_render tests/test_usb_render.cpp)
    target_link_libraries(test_usb_render PRIVATE cdp_usb_gles_render cdp_platform)
    target_compile_options(test_usb_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_usb_render PRIVATE
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/usb"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_usb_render player_champagne_gles)   # DLL d'ANGLE
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_usb_render COMMAND test_usb_render
                 --output "${CMAKE_BINARY_DIR}/usb_captures")
        set_tests_properties(test_usb_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Carrousel des pochettes sur toute la fenêtre (issue #28), dans plusieurs formes de fenêtre
    add_executable(test_usb_carousel_window tests/test_usb_carousel_window.cpp)
    target_link_libraries(test_usb_carousel_window PRIVATE cdp_usb_gles_render cdp_platform)
    target_compile_options(test_usb_carousel_window PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_usb_carousel_window PRIVATE
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/carrousel"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_usb_carousel_window player_champagne_gles)   # DLL d'ANGLE
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_usb_carousel_window COMMAND test_usb_carousel_window
                 --output "${CMAKE_BINARY_DIR}/usb_carousel_captures")
        set_tests_properties(test_usb_carousel_window PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Lecteur USB compact (1920x300), main droite et main gauche
    add_executable(test_usb_compact_render tests/test_usb_compact_render.cpp)
    target_link_libraries(test_usb_compact_render PRIVATE cdp_usb_gles_render cdp_platform)
    target_compile_options(test_usb_compact_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_usb_compact_render PRIVATE
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/compact"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_usb_compact_render player_champagne_gles)   # DLL d'ANGLE
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_usb_compact_render COMMAND test_usb_compact_render
                 --output "${CMAKE_BINARY_DIR}/usb_compact_captures")
        set_tests_properties(test_usb_compact_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Lecteur USB aux formats Android : portrait (460x1000) et large (844x390)
    add_executable(test_usb_android_render tests/test_usb_android_render.cpp)
    target_link_libraries(test_usb_android_render PRIVATE cdp_usb_gles_render cdp_platform)
    target_compile_options(test_usb_android_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_usb_android_render PRIVATE
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/android"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_usb_android_render player_champagne_gles)   # DLL d'ANGLE
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_usb_android_render COMMAND test_usb_android_render
                 --output "${CMAKE_BINARY_DIR}/usb_android_captures")
        set_tests_properties(test_usb_android_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
endif()

# Mini-chaîne à trois boîtiers : demande aussi le rendu du tuner et celui du lecteur de CD
if(CDP_BUILD_TESTS AND TARGET cdp_radio_gles_render AND TARGET cdp_cd_gles_render)
    add_executable(test_stack3_render tests/test_stack3_render.cpp)
    target_link_libraries(test_stack3_render PRIVATE
        cdp_usb_gles_render cdp_radio_gles_render cdp_cd_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_stack3_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_stack3_render PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/chaine3"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_stack3_render player_champagne_gles)
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_stack3_render COMMAND test_stack3_render
                 --output "${CMAKE_BINARY_DIR}/stack3_captures")
        set_tests_properties(test_stack3_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Pile de trois appareils compacts (1920x1080)
    add_executable(test_stack_compact tests/test_stack_compact.cpp)
    target_link_libraries(test_stack_compact PRIVATE
        cdp_usb_gles_render cdp_radio_gles_render cdp_cd_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_stack_compact PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_stack_compact PRIVATE
        CDP_TEST_LAYOUT_COMPACT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/compact.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/compact"
        CDP_TEST_TEXTURES="images/textures")
    if(TARGET player_champagne_gles)
        add_dependencies(test_stack_compact player_champagne_gles)
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_stack_compact COMMAND test_stack_compact
                 --output "${CMAKE_BINARY_DIR}/stack_compact_captures")
        set_tests_properties(test_stack_compact PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)
    endif()
endif()
