# Interface 2D en framebuffer (issue #34) : socle commun (images exportées par export_2d, toile,
# façade du lecteur de CD) sans GPU. Inclus par CMakeLists.txt quand l'interface 3D est construite.
set(_fb2d "${CMAKE_CURRENT_SOURCE_DIR}/plugins/fb2d")

add_library(cdp_fb2d STATIC
    ${_fb2d}/asset_set.cpp
    ${_fb2d}/canvas.cpp
    ${_fb2d}/cd_view.cpp
    ${_fb2d}/cover_image.cpp
    ${_fb2d}/definition_choice.cpp
    ${_fb2d}/pile_appliance2d.cpp
    ${_fb2d}/platform_fb.cpp
    ${_fb2d}/platform_window.cpp
    ${_fb2d}/switch_appliance2d.cpp)

# Lecteur USB 2D : logique d'écran de l'hôte 3D (sans rendu 3D) et façade composée des images exportées
if(TARGET cdp_usb_surface AND TARGET cdp_usb_ui)
    add_library(cdp_fb2d_usb STATIC ${_fb2d}/usb_face.cpp ${_fb2d}/usb_appliance2d.cpp ${_fb2d}/folder_browser.cpp)
    set_target_properties(cdp_fb2d_usb PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(cdp_fb2d_usb PUBLIC cdp_fb2d cdp_usb_surface cdp_usb_ui cdp_host cdp_platform)
    target_compile_options(cdp_fb2d_usb PRIVATE ${CDP_WARNING_FLAGS})
endif()

# Tuner 2D : logique d'écran de l'hôte 3D (sans rendu 3D) et façade composée des images exportées
if(TARGET cdp_radio_surface)
    add_library(cdp_fb2d_radio STATIC ${_fb2d}/tuner_view.cpp ${_fb2d}/radio_appliance2d.cpp)
    set_target_properties(cdp_fb2d_radio PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(cdp_fb2d_radio PUBLIC cdp_fb2d cdp_radio_surface cdp_host cdp_platform)
    target_compile_options(cdp_fb2d_radio PRIVATE ${CDP_WARNING_FLAGS})
endif()

# Lecteur de CD 2D : logique d'écran de l'hôte 3D, sans rendu 3D
add_library(cdp_fb2d_cd STATIC ${_fb2d}/cd_appliance2d.cpp)
set_target_properties(cdp_fb2d_cd PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(cdp_fb2d_cd PUBLIC cdp_fb2d cdp_ui_services cdp_ui_core cdp_host cdp_platform cdp_ui_shared cdp_audio)
target_compile_options(cdp_fb2d_cd PRIVATE ${CDP_WARNING_FLAGS})
set_target_properties(cdp_fb2d PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_fb2d PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${_fb2d})
target_link_libraries(cdp_fb2d PUBLIC cdp_cd_gles_core cdp_host nlohmann_json::nlohmann_json)
target_compile_options(cdp_fb2d PRIVATE ${CDP_WARNING_FLAGS})

# Hôte (plugin chargé par cdplayer avec --plugin) : fenêtre SDL ou framebuffer, sans OpenGL
add_library(player_champagne_fb2d MODULE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/host_fb2d/fb2d_host.cpp)
target_link_libraries(player_champagne_fb2d PRIVATE cdp_fb2d_cd cdp_platform Threads::Threads)
if(TARGET cdp_fb2d_usb)
    target_link_libraries(player_champagne_fb2d PRIVATE cdp_fb2d_usb)
    target_compile_definitions(player_champagne_fb2d PRIVATE CDP_FB2D_USB=1)
endif()
if(TARGET cdp_fb2d_radio)
    target_link_libraries(player_champagne_fb2d PRIVATE cdp_fb2d_radio)
    target_compile_definitions(player_champagne_fb2d PRIVATE CDP_FB2D_RADIO=1)
endif()
target_compile_options(player_champagne_fb2d PRIVATE ${CDP_WARNING_FLAGS})
set_target_properties(player_champagne_fb2d PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    PREFIX "")

# Essai de la façade du lecteur de CD : images produites par export_2d en 1024x600 (ignoré si
# l'outil n'est pas construit ou sans contexte OpenGL ES : les images manquent, code 77)
if(CDP_BUILD_TESTS AND TARGET export_2d AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
    set(_fb2d_assets "${CMAKE_BINARY_DIR}/fb2d_test_assets")
    add_test(NAME fb2d_assets
             COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui" --sortie "${_fb2d_assets}"
                     --appareil cd --finition champagne --orientation paysage,portrait
                     --rapport 16x9,4x3 --definition petit)
    set_tests_properties(fb2d_assets PROPERTIES FIXTURES_SETUP fb2d_assets SKIP_RETURN_CODE 77)
    add_executable(test_fb2d_cd tests/test_fb2d_cd.cpp)
    target_link_libraries(test_fb2d_cd PRIVATE cdp_fb2d cdp_platform)
    target_compile_options(test_fb2d_cd PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_fb2d_cd PRIVATE
        CDP_TEST_ASSETS="${_fb2d_assets}/cd/champagne/paysage_16x9/petit"
        CDP_TEST_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json")
    add_test(NAME test_fb2d_cd COMMAND test_fb2d_cd)
    add_executable(test_fb2d_cd_appliance tests/test_fb2d_cd_appliance.cpp)
    target_link_libraries(test_fb2d_cd_appliance PRIVATE cdp_fb2d_cd cdp_platform)
    target_compile_options(test_fb2d_cd_appliance PRIVATE ${CDP_WARNING_FLAGS})
    target_compile_definitions(test_fb2d_cd_appliance PRIVATE CDP_TEST_ASSETS="${_fb2d_assets}/cd/champagne/paysage_16x9/petit"
        CDP_TEST_ROOT="${_fb2d_assets}")
    add_test(NAME test_fb2d_cd_appliance COMMAND test_fb2d_cd_appliance)
    set_tests_properties(test_fb2d_cd_appliance PROPERTIES FIXTURES_REQUIRED fb2d_assets SKIP_RETURN_CODE 77
                         ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui")
    set_tests_properties(test_fb2d_cd PROPERTIES FIXTURES_REQUIRED fb2d_assets SKIP_RETURN_CODE 77
                         ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui")
    if(TARGET cdp_fb2d_radio)
        add_test(NAME fb2d_assets_tuner
                 COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui" --sortie "${_fb2d_assets}"
                         --appareil tuner --facade 1,2,3 --finition champagne --orientation paysage
                         --rapport 16x9 --definition petit)
        set_tests_properties(fb2d_assets_tuner PROPERTIES FIXTURES_SETUP fb2d_assets_tuner SKIP_RETURN_CODE 77)
        add_executable(test_fb2d_radio_appliance tests/test_fb2d_radio_appliance.cpp)
        target_link_libraries(test_fb2d_radio_appliance PRIVATE cdp_fb2d_radio cdp_platform)
        target_include_directories(test_fb2d_radio_appliance PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests
                                   ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
        target_compile_options(test_fb2d_radio_appliance PRIVATE ${CDP_WARNING_FLAGS})
        target_compile_definitions(test_fb2d_radio_appliance PRIVATE CDP_TEST_ROOT="${_fb2d_assets}")
        add_test(NAME test_fb2d_radio_appliance COMMAND test_fb2d_radio_appliance)
        set_tests_properties(test_fb2d_radio_appliance PROPERTIES FIXTURES_REQUIRED fb2d_assets_tuner SKIP_RETURN_CODE 77
                             ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui;CDPLAT_IN3D_STATE_DIR=${CMAKE_BINARY_DIR}/fb2d_test_state")
    endif()
    # Mode pile : les trois appareils compacts (rapport « pile »), dans leur propre dossier d'images
    if(TARGET cdp_fb2d_radio)
        set(_fb2d_pile "${CMAKE_BINARY_DIR}/fb2d_pile_assets")
        add_test(NAME fb2d_assets_pile
                 COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui" --sortie "${_fb2d_pile}"
                         --appareil cd,tuner,usb --facade 1 --finition champagne --orientation paysage
                         --rapport pile --definition petit)
        set_tests_properties(fb2d_assets_pile PROPERTIES FIXTURES_SETUP fb2d_assets_pile SKIP_RETURN_CODE 77)
        if(TARGET cdp_fb2d_usb)
            # Lecteur USB : compact (pile) et standard 16/9, dans le même dossier d'images
            add_test(NAME fb2d_assets_usb
                     COMMAND export_2d --ui "${CMAKE_CURRENT_SOURCE_DIR}/ui" --sortie "${_fb2d_pile}"
                             --appareil usb --finition champagne --orientation paysage
                             --rapport 16x9 --definition petit)
            set_tests_properties(fb2d_assets_usb PROPERTIES FIXTURES_SETUP fb2d_assets_pile SKIP_RETURN_CODE 77)
            add_executable(test_fb2d_usb_appliance tests/test_fb2d_usb_appliance.cpp)
            target_link_libraries(test_fb2d_usb_appliance PRIVATE cdp_fb2d_usb cdp_platform)
            target_include_directories(test_fb2d_usb_appliance PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests
                                       ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
            target_compile_options(test_fb2d_usb_appliance PRIVATE ${CDP_WARNING_FLAGS})
            target_compile_definitions(test_fb2d_usb_appliance PRIVATE CDP_TEST_ROOT="${_fb2d_pile}")
            add_test(NAME test_fb2d_usb_appliance COMMAND test_fb2d_usb_appliance)
            set_tests_properties(test_fb2d_usb_appliance PROPERTIES FIXTURES_REQUIRED fb2d_assets_pile SKIP_RETURN_CODE 77
                                 ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui;CDPLAT_IN3D_STATE_DIR=${CMAKE_BINARY_DIR}/fb2d_test_state_usb")
        endif()
        add_executable(test_fb2d_pile tests/test_fb2d_pile.cpp)
        target_link_libraries(test_fb2d_pile PRIVATE cdp_fb2d_cd cdp_fb2d_radio cdp_platform)
        target_include_directories(test_fb2d_pile PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests
                                   ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
        target_compile_options(test_fb2d_pile PRIVATE ${CDP_WARNING_FLAGS})
        target_compile_definitions(test_fb2d_pile PRIVATE CDP_TEST_ROOT="${_fb2d_pile}")
        add_test(NAME test_fb2d_pile COMMAND test_fb2d_pile)
        set_tests_properties(test_fb2d_pile PROPERTIES FIXTURES_REQUIRED fb2d_assets_pile SKIP_RETURN_CODE 77
                             ENVIRONMENT "CDPLAT_IN3D_UI_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/ui;CDPLAT_IN3D_STATE_DIR=${CMAKE_BINARY_DIR}/fb2d_test_state")
    endif()
endif()

# Choix de la définition d'après l'écran : arborescence factice, sans images ni OpenGL
if(CDP_BUILD_TESTS AND TARGET cdp_fb2d)
    add_executable(test_fb2d_switch tests/test_fb2d_switch.cpp)
    target_link_libraries(test_fb2d_switch PRIVATE cdp_fb2d)
    target_include_directories(test_fb2d_switch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_compile_options(test_fb2d_switch PRIVATE ${CDP_WARNING_FLAGS})
    add_test(NAME test_fb2d_switch COMMAND test_fb2d_switch)
    add_executable(test_fb2d_choice tests/test_fb2d_choice.cpp)
    target_link_libraries(test_fb2d_choice PRIVATE cdp_fb2d cdp_platform)
    target_compile_options(test_fb2d_choice PRIVATE ${CDP_WARNING_FLAGS})
    add_test(NAME test_fb2d_choice COMMAND test_fb2d_choice)
endif()
