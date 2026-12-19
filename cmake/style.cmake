# Interface unifiée à styles : contrat et adaptateurs des trois appareils (lot 1, #42)
add_library(cdp_style_contract STATIC ${CMAKE_CURRENT_SOURCE_DIR}/style/contrat/contract.cpp)
target_include_directories(cdp_style_contract PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(cdp_style_adapters STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/cd_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/radio_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/usb_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/eq_window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/wifi_window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/folder_window.cpp)
target_link_libraries(cdp_style_adapters PUBLIC cdp_style_contract cdp_ui_core cdp_radio_ui cdp_usb_ui
    cdp_usb_messages cdp_platform cdp_ui_shared)

foreach(_target cdp_style_contract cdp_style_adapters)
    set_target_properties(${_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(${_target} PRIVATE ${CDP_WARNING_FLAGS})
endforeach()

if(CDP_BUILD_TESTS)
    cdp_add_test(test_style_adapters cdp_style_adapters)
    target_link_libraries(test_ui_controller PRIVATE cdp_style_adapters)
endif()

# Surface de dessin et texte
add_library(cdp_style_surface STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/style/surface/canvas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/surface/text.cpp)
target_include_directories(cdp_style_surface PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(cdp_style_surface SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
set_target_properties(cdp_style_surface PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_style_surface PRIVATE ${CDP_WARNING_FLAGS})

if(CDP_BUILD_TESTS)
    cdp_add_test(test_style_surface cdp_style_surface)
    target_include_directories(test_style_surface SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_compile_definitions(test_style_surface PRIVATE
        CDP_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/third_party/dejavu/DejaVuSansMono.ttf"
        CDP_TEST_STYLES="${CMAKE_CURRENT_SOURCE_DIR}/styles")
endif()

# Moteur : chargement d'un paquet de style, disposition, composants et contacts
add_library(cdp_style_engine STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/load.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/path.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/dot_font.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/moteur/carrousel.cpp)
target_link_libraries(cdp_style_engine PUBLIC cdp_style_contract cdp_style_surface
    PRIVATE nlohmann_json::nlohmann_json)
set_target_properties(cdp_style_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_style_engine PRIVATE ${CDP_WARNING_FLAGS})

if(CDP_BUILD_TESTS)
    cdp_add_test(test_style_engine cdp_style_engine)
    target_include_directories(test_style_engine SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_compile_definitions(test_style_engine PRIVATE CDP_TEST_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# Sortie directe sur le framebuffer Linux (Raspberry Pi) : ni serveur graphique ni OpenGL
if(UNIX AND NOT APPLE AND NOT CDP_OS_ANDROID)
    add_library(cdp_style_output STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/style/sortie/entrees.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/style/sortie/framebuffer.cpp)
    target_link_libraries(cdp_style_output PUBLIC cdp_style_surface)
    set_target_properties(cdp_style_output PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(cdp_style_output PRIVATE ${CDP_WARNING_FLAGS})
    if(CDP_BUILD_TESTS)
        cdp_add_test(test_style_output cdp_style_output)
    endif()
endif()

# Interface unifiée : fenêtre, les trois appareils et un style (essai : --plugin)
if(TARGET SDL3::SDL3 AND TARGET cdp_radio_engine)
    # Android : liée dans libmain.so, il n'y a pas de plugin à charger
    set(_cdp_style_kind MODULE)
    if(CDP_OS_ANDROID)
        set(_cdp_style_kind STATIC)
    endif()
    add_library(interface_unifiee ${_cdp_style_kind}
        ${CMAKE_CURRENT_SOURCE_DIR}/plugins/host_style/style_host.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/plugins/common/keymap.cpp)
    target_include_directories(interface_unifiee PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/common)
    target_include_directories(interface_unifiee SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
    target_link_libraries(interface_unifiee PRIVATE
        cdp_style_engine cdp_style_adapters cdp_radio_ui cdp_usb_ui cdp_ui_core cdp_ui_services
        cdp_host cdp_audio cdp_platform cdp_ui_shared SDL3::SDL3 Threads::Threads
        nlohmann_json::nlohmann_json)
    if(CDP_BUILD_CD)
        target_compile_definitions(interface_unifiee PRIVATE CDP_STYLE_CD=1)
    endif()
    if(TARGET cdp_style_output)
        target_compile_definitions(interface_unifiee PRIVATE CDP_STYLE_FRAMEBUFFER=1)
        target_link_libraries(interface_unifiee PRIVATE cdp_style_output)
    endif()
    # Carrousel des pochettes en OpenGL ES, chargé par SDL à l'ouverture seulement. Inutile (et
    # sans en-têtes OpenGL ES) sur un système sans Mesa, dont la sortie est le framebuffer :
    # -DCDP_STYLE_CARROUSEL_3D=OFF
    option(CDP_STYLE_CARROUSEL_3D "Carrousel 3D des pochettes (OpenGL ES, fenêtre SDL)" ON)
    if(CDP_STYLE_CARROUSEL_3D)
        target_sources(interface_unifiee PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/style/sortie/carrousel_gles.cpp)
        target_compile_definitions(interface_unifiee PRIVATE CDP_STYLE_CARROUSEL_3D=1)
    endif()
    target_compile_options(interface_unifiee PRIVATE ${CDP_WARNING_FLAGS})
    set_target_properties(interface_unifiee PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
        PREFIX "")
    # Recopiés à chaque construction : après un changement de style seul, rien n'est relié
    add_custom_target(style_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/styles" "${CMAKE_BINARY_DIR}/styles"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/styles/commun"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/messages" "${CMAKE_BINARY_DIR}/styles/commun/messages"
        COMMAND ${CMAKE_COMMAND} -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/appareils/cd/standard.json" "${CMAKE_BINARY_DIR}/styles/commun/cd.json"
        VERBATIM)
    add_dependencies(interface_unifiee style_assets)
endif()

if(CDP_BUILD_TESTS AND TARGET SDL3::SDL3)
    cdp_add_test(test_keymap SDL3::SDL3)
    target_sources(test_keymap PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/common/keymap.cpp)
endif()
