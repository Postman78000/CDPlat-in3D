# Outil de développement export_2d : éléments 2D de l'interface 3D (images de fond, touches, volume,
# fenêtres) pour l'interface 2D en framebuffer du Raspberry Pi. Jamais installé. Il rend la façade de
# chaque appareil avec le vrai moteur de rendu, hors écran (contexte OpenGL ES 2.0 requis).
# Inclus par CMakeLists.txt quand CDP_BUILD_EXPORT_TOOLS est actif, après les modules radio et USB.
add_executable(export_2d ${CMAKE_CURRENT_SOURCE_DIR}/tools/export_2d.cpp)
target_link_libraries(export_2d PRIVATE cdp_cd_gles_render cdp_ui_core cdp_platform)
if(TARGET cdp_radio_gles_render)
    target_link_libraries(export_2d PRIVATE cdp_radio_gles_render)
    target_compile_definitions(export_2d PRIVATE CDP_EXPORT_RADIO)
endif()
if(TARGET cdp_usb_gles_render)
    target_link_libraries(export_2d PRIVATE cdp_usb_gles_render)
    target_compile_definitions(export_2d PRIVATE CDP_EXPORT_USB)
endif()
target_compile_options(export_2d PRIVATE ${CDP_WARNING_FLAGS})
add_dependencies(export_2d player_champagne_gles)

# Recompose la façade à partir des images exportées et la compare au rendu 3D (écart moyen borné) ;
# ignoré sans contexte OpenGL ES 2.0 (code 77)
if(CDP_BUILD_TESTS AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
    add_test(NAME test_export_2d
             COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui"
                     --sortie "${CMAKE_BINARY_DIR}/export_2d_test"
                     --rapport 16x9 --definition petit --verifier)
    set_tests_properties(test_export_2d PROPERTIES SKIP_RETURN_CODE 77)
endif()
