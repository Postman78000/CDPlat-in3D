# Interface unifiée à styles : contrat et adaptateurs des trois appareils (lot 1, #42)
add_library(cdp_style_contract STATIC ${CMAKE_CURRENT_SOURCE_DIR}/style/contrat/contract.cpp)
target_include_directories(cdp_style_contract PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(cdp_style_adapters STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/cd_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/radio_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/style/adaptateurs/usb_adapter.cpp)
target_link_libraries(cdp_style_adapters PUBLIC cdp_style_contract cdp_ui_core cdp_radio_ui cdp_usb_ui
    cdp_usb_messages)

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
        CDP_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/ui/polices/DejaVuSansMono.ttf")
endif()
