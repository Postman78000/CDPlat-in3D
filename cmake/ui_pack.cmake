# Pack d'interface (« docs/Cahier des charges — Interface définie en JSON et pack binaire.md », J1) :
# bibliothèque cdp_ui_pack, outil cdpack, clés de signature, cible ui_pack.
# Inclus par le CMakeLists.txt racine.

find_package(miniz CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG QUIET)
if(NOT TARGET unofficial-sodium::sodium)
    # Hors vcpkg (Buildroot, distributions) : libsodium n'installe qu'un fichier pkg-config
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CDP_SODIUM REQUIRED IMPORTED_TARGET libsodium)
    add_library(unofficial-sodium::sodium INTERFACE IMPORTED)
    target_link_libraries(unofficial-sodium::sodium INTERFACE PkgConfig::CDP_SODIUM)
endif()
find_package(nlohmann_json_schema_validator CONFIG REQUIRED)

set(_ui_pack "${CMAKE_CURRENT_SOURCE_DIR}/plugins/common/ui_pack")
add_library(cdp_ui_pack STATIC
    ${_ui_pack}/signature.cpp
    ${_ui_pack}/validate.cpp
    ${_ui_pack}/build.cpp
    ${_ui_pack}/resources.cpp)
set_target_properties(cdp_ui_pack PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cdp_ui_pack PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cdp_ui_pack PUBLIC
    cdp_platform nlohmann_json::nlohmann_json miniz::miniz unofficial-sodium::sodium
    nlohmann_json_schema_validator::validator)
target_compile_options(cdp_ui_pack PRIVATE ${CDP_WARNING_FLAGS})

add_executable(cdpack tools/cdpack/main.cpp)
target_link_libraries(cdpack PRIVATE cdp_ui_pack)
target_compile_options(cdpack PRIVATE ${CDP_WARNING_FLAGS})

# Compilation croisée (Android) : cdpack construit pour la cible ne peut pas s'exécuter ici.
# Le pack est fabriqué par un cdpack de la machine de compilation, par exemple celui du build
# Windows ou Linux (CDP_HOST_CDPACK), qui fournit aussi la clé de développement
set(CDP_HOST_CDPACK "" CACHE FILEPATH "cdpack de la machine de compilation (compilation croisée)")
if(CMAKE_CROSSCOMPILING)
    if(NOT CDP_HOST_CDPACK OR NOT EXISTS "${CDP_HOST_CDPACK}")
        message(FATAL_ERROR "Compilation croisée : -DCDP_HOST_CDPACK=<cdpack de la machine> est requis "
            "(construisez d'abord le preset windows-msvc-release ou linux-release)")
    endif()
    set(_cdpack_cmd "${CDP_HOST_CDPACK}")
    set(_cdpack_dep "${CDP_HOST_CDPACK}")
else()
    set(_cdpack_cmd cdpack)
    set(_cdpack_dep cdpack)
endif()

# ---------------------------------------------------------------- clés de signature (EF-SIG-02/03)
# CDP_UI_PACK_KEY=developpement : clé produite au premier build dans le dossier de build, jamais
# commitée. officielle : clé publique du dépôt (keys/interface_pack_officielle.pub), clé privée chez
# l'auteur (variable d'environnement CDPLAT_IN3D_PACK_KEY).
set(CDP_UI_PACK_KEY "developpement" CACHE STRING "Clé de signature du pack : developpement ou officielle")
set_property(CACHE CDP_UI_PACK_KEY PROPERTY STRINGS developpement officielle)
set(_ui_keys "${CMAKE_BINARY_DIR}/ui_pack_keys")
if(CDP_UI_PACK_KEY STREQUAL "officielle")
    set(_ui_pub "${CMAKE_CURRENT_SOURCE_DIR}/keys/interface_pack_officielle.pub")
    if(NOT EXISTS "${_ui_pub}")
        message(FATAL_ERROR "CDP_UI_PACK_KEY=officielle : keys/interface_pack_officielle.pub est absente. "
            "Produisez la paire avec « cdpack keygen -o <préfixe> », commitez la clé publique et gardez la clé privée hors du dépôt.")
    endif()
    if("$ENV{CDPLAT_IN3D_PACK_KEY}" STREQUAL "" OR NOT EXISTS "$ENV{CDPLAT_IN3D_PACK_KEY}")
        message(FATAL_ERROR "CDP_UI_PACK_KEY=officielle : la variable d'environnement CDPLAT_IN3D_PACK_KEY doit désigner la clé privée officielle.")
    endif()
    set(CDP_UI_PACK_SIGNING_KEY "$ENV{CDPLAT_IN3D_PACK_KEY}")
elseif(CDP_UI_PACK_KEY STREQUAL "developpement")
    set(_ui_pub "${_ui_keys}/dev.pub")
    set(CDP_UI_PACK_SIGNING_KEY "${_ui_keys}/dev.key")
    add_custom_command(
        OUTPUT "${_ui_keys}/dev.key" "${_ui_keys}/dev.pub"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_ui_keys}"
        COMMAND ${_cdpack_cmd} keygen -o "${_ui_keys}/dev"
        COMMENT "Clé de signature de développement du pack d'interface"
        VERBATIM)
else()
    message(FATAL_ERROR "CDP_UI_PACK_KEY doit valoir developpement ou officielle")
endif()
# En-tête de la clé publique attendue par le programme (compilée, EF-SIG-03)
set(_ui_key_header "${CMAKE_BINARY_DIR}/ui_pack_generated/ui_pack_pubkey.h")
# Cible toujours exécutée : le script ne réécrit l'en-tête que si la clé a changé, ce qui évite de
# se fier aux dates des fichiers (une clé publique remplacée doit toujours être recompilée)
add_custom_target(ui_pack_key
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_ui_pub}" "-DOUTPUT=${_ui_key_header}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ui_pack_key_header.cmake"
    BYPRODUCTS "${_ui_key_header}"
    DEPENDS "${_ui_pub}"
    COMMENT "Clé publique du pack d'interface"
    VERBATIM)
add_library(cdp_ui_pack_key INTERFACE)
add_dependencies(cdp_ui_pack_key ui_pack_key)
target_include_directories(cdp_ui_pack_key INTERFACE "${CMAKE_BINARY_DIR}/ui_pack_generated")
# Service partagé des appareils : clé publique et version du programme compilées. Séparé de
# cdp_ui_pack, car cdpack produit les clés dont l'en-tête dépend
add_library(cdp_ui_shared STATIC ${_ui_pack}/shared.cpp ${_ui_pack}/key_bindings.cpp ${_ui_pack}/messages.cpp ${_ui_pack}/delays.cpp)
set_target_properties(cdp_ui_shared PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(cdp_ui_shared PUBLIC cdp_ui_pack PRIVATE cdp_ui_pack_key)
add_dependencies(cdp_ui_shared ui_pack_key)
target_compile_options(cdp_ui_shared PRIVATE ${CDP_WARNING_FLAGS})
target_compile_definitions(cdp_ui_shared PRIVATE CDP_PROGRAM_VERSION="${PROJECT_VERSION}")

# ---------------------------------------------------------------- cible ui_pack
# Fabrique interface.cdpack à partir de ui/ (créé au jalon J2) ; un pack invalide fait échouer le build
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui/manifest.json")
    file(GLOB_RECURSE _ui_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/*")
    add_custom_command(
        OUTPUT "${CMAKE_BINARY_DIR}/interface.cdpack"
        COMMAND ${_cdpack_cmd} build "${CMAKE_CURRENT_SOURCE_DIR}/ui" -o "${CMAKE_BINARY_DIR}/interface.cdpack"
            --version "${PROJECT_VERSION}" --key "${CDP_UI_PACK_SIGNING_KEY}"
        DEPENDS ${_cdpack_dep} ${_ui_sources} "${CDP_UI_PACK_SIGNING_KEY}"
        COMMENT "Pack d'interface"
        VERBATIM)
    add_custom_target(ui_pack ALL DEPENDS "${CMAKE_BINARY_DIR}/interface.cdpack")
    # La règle qui crée la clé ne doit tourner que dans une cible : lancée par deux cibles en
    # parallèle (Makefile), le pack serait signé par une autre clé que celle compilée
    add_dependencies(ui_pack ui_pack_key)
endif()

# ---------------------------------------------------------------- tests
if(CDP_BUILD_TESTS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui/manifest.json")
        # Le dossier source ui/ est valide (manifeste, JSON, références, messages)
        add_test(NAME test_ui_source COMMAND cdpack check "${CMAKE_CURRENT_SOURCE_DIR}/ui")
        # Le pack installé est celui du build, signé par la clé compilée (EF-PCK-10)
        add_test(NAME test_ui_pack_install COMMAND ${CMAKE_COMMAND}
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}" "-DCDPACK=$<TARGET_FILE:cdpack>"
            "-DPUBLIC_KEY=${_ui_pub}" "-DVERSION=${PROJECT_VERSION}"
            "-DPREFIX=${CMAKE_BINARY_DIR}/ui_pack_install_test" "-DWINDOWS=${CDP_OS_WINDOWS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/test_ui_pack_install.cmake")
    endif()
    foreach(_t test_ui_pack_format test_ui_pack_reproductible test_ui_pack_errors)
        cdp_add_test(${_t} cdp_ui_pack)
    endforeach()
    cdp_add_test(test_ui_pack_signature cdp_ui_pack cdp_ui_pack_key)
    if(CDP_UI_PACK_KEY STREQUAL "developpement")
        target_compile_definitions(test_ui_pack_signature PRIVATE
            CDP_UI_PACK_DEV_KEY="${_ui_keys}/dev.key")
        add_dependencies(test_ui_pack_signature ui_pack_key)
        # La clé privée de développement doit exister avant le test
        add_custom_target(ui_pack_dev_key DEPENDS "${_ui_keys}/dev.key" "${_ui_keys}/dev.pub")
        add_dependencies(test_ui_pack_signature ui_pack_dev_key)
        add_dependencies(ui_pack_dev_key ui_pack_key)
    endif()
endif()

if(CDP_BUILD_TESTS)
    cdp_add_test(test_ui_messages cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_messages PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_ui_journal cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_journal PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    cdp_add_test(test_ui_reload cdp_ui_shared nlohmann_json::nlohmann_json)
    target_compile_definitions(test_ui_reload PRIVATE CDP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()
