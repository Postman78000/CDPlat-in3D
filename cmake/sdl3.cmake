# SDL3 et, sous Windows, ANGLE. Inclus par le CMakeLists.txt racine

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
