# Interface 2D en framebuffer (issue #34) : socle commun (images exportées par export_2d, toile,
# façade du lecteur de CD) sans GPU. Inclus par CMakeLists.txt quand l'interface 3D est construite.
set(_fb2d "${CMAKE_CURRENT_SOURCE_DIR}/plugins/fb2d")

add_library(cdp_fb2d STATIC
    ${_fb2d}/asset_set.cpp
    ${_fb2d}/canvas.cpp
    ${_fb2d}/cd_view.cpp)
set_target_properties(cdp_fb2d PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_fb2d PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${_fb2d})
target_link_libraries(cdp_fb2d PUBLIC cdp_cd_gles_core nlohmann_json::nlohmann_json)
target_compile_options(cdp_fb2d PRIVATE ${CDP_WARNING_FLAGS})

# Essai de la façade du lecteur de CD : images produites par export_2d en 1024x600 (ignoré si
# l'outil n'est pas construit ou sans contexte OpenGL ES : les images manquent, code 77)
if(CDP_BUILD_TESTS AND TARGET export_2d AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
    set(_fb2d_assets "${CMAKE_BINARY_DIR}/fb2d_test_assets")
    add_test(NAME fb2d_assets
             COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui" --sortie "${_fb2d_assets}"
                     --appareil cd --finition champagne --orientation paysage --rapport 16x9
                     --definition petit)
    set_tests_properties(fb2d_assets PROPERTIES FIXTURES_SETUP fb2d_assets SKIP_RETURN_CODE 77)
    add_executable(test_fb2d_cd tests/test_fb2d_cd.cpp)
    target_link_libraries(test_fb2d_cd PRIVATE cdp_fb2d cdp_platform)
    target_compile_options(test_fb2d_cd PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_fb2d_cd PRIVATE
        CDP_TEST_ASSETS="${_fb2d_assets}/cd/champagne/paysage_16x9/petit"
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json")
    add_test(NAME test_fb2d_cd COMMAND test_fb2d_cd)
    set_tests_properties(test_fb2d_cd PROPERTIES FIXTURES_REQUIRED fb2d_assets SKIP_RETURN_CODE 77
                         ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui")
endif()
