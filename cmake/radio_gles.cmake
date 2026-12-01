# Façades 3D du tuner (docs/CDC_tuner_webradio_3D.md §4 et §5)
# Inclus quand le tuner et l'interface 3D sont construits.

set(_rgles "${CMAKE_CURRENT_SOURCE_DIR}/plugins/radio_gles")
set(_rres "${CMAKE_CURRENT_SOURCE_DIR}/radio/ressources")

set(_radio_generated "${CMAKE_CURRENT_BINARY_DIR}/radio_generated")
add_custom_command(
    OUTPUT "${_radio_generated}/radio_embedded.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_radio_generated}"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_rres}/webradio.json"
        "-DOUTPUT=${_radio_generated}/radio_embedded.h" -P "${_rgles}/embed_layout.cmake"
    DEPENDS "${_rres}/webradio.json" "${_rgles}/embed_layout.cmake"
    COMMENT "Intégration de la mise en page du tuner"
    VERBATIM)

# Sans GPU : mise en page, cadrans, contacts
add_library(cdp_radio_gles_core STATIC
    ${_rgles}/core/radio_gauge.cpp
    ${_rgles}/core/radio_interaction.cpp
    ${_rgles}/core/radio_layout.cpp
    "${_radio_generated}/radio_embedded.h")
target_include_directories(cdp_radio_gles_core PUBLIC ${_rgles})
target_include_directories(cdp_radio_gles_core PRIVATE "${_radio_generated}")
target_link_libraries(cdp_radio_gles_core PUBLIC cdp_gles_core cdp_radio_ui cdp_text)

add_library(cdp_radio_gles_render STATIC
    ${_rgles}/render/radio_scene.cpp)
target_link_libraries(cdp_radio_gles_render PUBLIC cdp_radio_gles_core)

# Le tuner dans l'hôte 3D
add_library(cdp_radio_appliance STATIC ${_rgles}/radio_appliance.cpp)
target_link_libraries(cdp_radio_appliance PUBLIC cdp_radio_gles_render cdp_host)

foreach(_target cdp_radio_gles_core cdp_radio_gles_render cdp_radio_appliance)
    set_target_properties(${_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    list(APPEND CDP_TARGETS ${_target})
endforeach()

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    cdp_add_test(test_radio_layout cdp_radio_gles_core)
    cdp_add_test(test_knob cdp_radio_gles_core)

    # Mini-chaîne : les deux appareils dans la même scène
    add_executable(test_stack_render tests/test_stack_render.cpp)
    target_link_libraries(test_stack_render PRIVATE
        cdp_radio_gles_render cdp_cd_gles_render cdp_ui_core cdp_platform)
    target_compile_options(test_stack_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_stack_render PRIVATE
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/plugins/player_champagne/ressources/ressources.json"
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/chaine"
        CDP_TEST_TEXTURES="${CMAKE_CURRENT_SOURCE_DIR}/resources/images")
    if(TARGET player_champagne_gles)
        add_dependencies(test_stack_render player_champagne_gles)
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_stack_render COMMAND test_stack_render
                 --output "${CMAKE_BINARY_DIR}/stack_captures")
        set_tests_properties(test_stack_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()

    # Rendu comparé à des images de référence ; ignoré sans contexte OpenGL ES
    add_executable(test_radio_render tests/test_radio_render.cpp)
    target_link_libraries(test_radio_render PRIVATE cdp_radio_gles_render cdp_platform)
    target_compile_options(test_radio_render PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_radio_render PRIVATE
        CDP_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/tests/references/radio"
        CDP_TEST_TEXTURES="${CMAKE_CURRENT_SOURCE_DIR}/resources/images")
    if(TARGET player_champagne_gles)
        add_dependencies(test_radio_render player_champagne_gles)   # DLL d'ANGLE
    endif()
    if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
        add_test(NAME test_radio_render COMMAND test_radio_render
                 --output "${CMAKE_BINARY_DIR}/radio_captures")
        set_tests_properties(test_radio_render PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
endif()
