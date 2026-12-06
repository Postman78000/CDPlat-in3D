# Bibliothèques communes au tuner et au lecteur USB : FFmpeg et décodage AAC
# Inclus par le CMakeLists.txt racine quand l'un des deux est construit

# ---------------------------------------------------------------- FFmpeg
# Réception, découpage et décodage des formats libres. Sous Windows, port vcpkg
# de surcharge compilé sans AAC (vcpkg-overlay/ffmpeg) ; sous Linux, les
# bibliothèques de la distribution. CDP_FFMPEG_ROOT : racine d'en-têtes
# supplémentaire (paquets de développement extraits sans droits d'administrateur)
set(CDP_FFMPEG_ROOT "" CACHE PATH "Racine supplémentaire des en-têtes FFmpeg")
add_library(cdp_ffmpeg INTERFACE)
if(CDP_OS_WINDOWS OR CDP_OS_ANDROID)
    find_package(FFMPEG REQUIRED)
    target_include_directories(cdp_ffmpeg SYSTEM INTERFACE ${FFMPEG_INCLUDE_DIRS})
    target_link_directories(cdp_ffmpeg INTERFACE ${FFMPEG_LIBRARY_DIRS})
    target_link_libraries(cdp_ffmpeg INTERFACE ${FFMPEG_LIBRARIES})
else()
    set(_ffmpeg_hints "")
    if(CDP_FFMPEG_ROOT)
        set(_ffmpeg_hints "${CDP_FFMPEG_ROOT}/usr/include/${CMAKE_LIBRARY_ARCHITECTURE}"
                          "${CDP_FFMPEG_ROOT}/usr/include")
    endif()
    find_path(CDP_FFMPEG_INCLUDE_DIR libavformat/avformat.h HINTS ${_ffmpeg_hints})
    # avconfig.h dépend de l'architecture sous Debian
    find_path(CDP_FFMPEG_ARCH_INCLUDE_DIR libavutil/avconfig.h HINTS ${_ffmpeg_hints})
    if(NOT CDP_FFMPEG_INCLUDE_DIR OR NOT CDP_FFMPEG_ARCH_INCLUDE_DIR)
        message(FATAL_ERROR "En-têtes FFmpeg introuvables (libavformat-dev, "
            "libavcodec-dev, libswresample-dev), ou "
            "-DCDP_BUILD_RADIO=OFF -DCDP_BUILD_USB=OFF")
    endif()
    target_include_directories(cdp_ffmpeg SYSTEM INTERFACE
        ${CDP_FFMPEG_INCLUDE_DIR} ${CDP_FFMPEG_ARCH_INCLUDE_DIR})
    foreach(_lib avformat avcodec swresample avutil)
        string(TOUPPER ${_lib} _upper)
        # Sans les liens des paquets de développement, le SONAME est utilisé
        set(_version "${CDP_FFMPEG_INCLUDE_DIR}/lib${_lib}/version_major.h")
        if(NOT EXISTS "${_version}")   # libavutil
            set(_version "${CDP_FFMPEG_INCLUDE_DIR}/lib${_lib}/version.h")
        endif()
        file(STRINGS "${_version}" _major_line REGEX "define LIB${_upper}_VERSION_MAJOR")
        string(REGEX MATCH "[0-9]+$" _major "${_major_line}")
        find_library(CDP_${_upper}_LIB NAMES ${_lib} "lib${_lib}.so.${_major}" REQUIRED)
        target_link_libraries(cdp_ffmpeg INTERFACE ${CDP_${_upper}_LIB})
    endforeach()
endif()

# ---------------------------------------------------------------- AAC
# Aucun décodeur n'est fourni : ceux du système ou de l'utilisateur sont chargés
# à l'exécution
set(_aac "${CMAKE_CURRENT_SOURCE_DIR}/plugins/common/aac")
add_library(cdp_aac STATIC
    ${_aac}/aac_chain.cpp
    ${_aac}/aac_factory.cpp
    ${_aac}/decoder_help.cpp
    ${_aac}/adts.cpp
    ${_aac}/libav_aac.cpp)
target_include_directories(cdp_aac PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_aac PUBLIC cdp_platform cdp_ui_shared cdp_ffmpeg Threads::Threads nlohmann_json::nlohmann_json)
if(CDP_OS_WINDOWS)
    target_sources(cdp_aac PRIVATE ${_aac}/mf_aac.cpp)
    # mfplat.dll est chargée à l'exécution
    target_link_libraries(cdp_aac PUBLIC ole32 mfuuid wmcodecdspuuid)
elseif(CDP_OS_ANDROID)
    # Décodeur AAC du système (MediaCodec du NDK, EF-AND-50)
    target_sources(cdp_aac PRIVATE ${_aac}/mediacodec_aac.cpp)
    target_link_libraries(cdp_aac PUBLIC ${CMAKE_DL_LIBS} mediandk)
else()
    target_sources(cdp_aac PRIVATE ${_aac}/gstreamer_aac.cpp)
    target_link_libraries(cdp_aac PUBLIC ${CMAKE_DL_LIBS})
endif()
set_target_properties(cdp_aac PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cdp_aac PRIVATE ${CDP_WARNING_FLAGS})

if(CDP_BUILD_TESTS AND CDP_OS_WINDOWS)
    # Le FFmpeg fourni avec le programme ne contient aucun AAC
    cdp_add_test(test_codecs_fournis cdp_ffmpeg)
endif()
