# cdpack seul, pour la machine de compilation (Buildroot : compilation croisée de l'image).
# Le CMakeLists.txt de la racine configure toute l'application (SDL3, FFmpeg...) : ce projet
# reprend uniquement les sources de l'outil de fabrication du pack d'interface. Les sources sont
# celles de cmake/ui_pack.cmake ; en cas de fichier ajouté là-bas, l'ajouter ici aussi.
cmake_minimum_required(VERSION 3.21)
project(cdpack-hote LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(CDP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
get_filename_component(CDP_ROOT "${CDP_ROOT}/.." ABSOLUTE)

find_package(Threads REQUIRED)
find_package(nlohmann_json 3.11 CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(nlohmann_json_schema_validator CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG QUIET)
if(NOT TARGET unofficial-sodium::sodium)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
    add_library(unofficial-sodium::sodium INTERFACE IMPORTED)
    target_link_libraries(unofficial-sodium::sodium INTERFACE PkgConfig::SODIUM)
endif()

add_executable(cdpack
    ${CDP_ROOT}/tools/cdpack/main.cpp
    ${CDP_ROOT}/core/equalizer.cpp
    ${CDP_ROOT}/core/platform_paths.cpp
    ${CDP_ROOT}/core/plugin_loader.cpp
    ${CDP_ROOT}/plugins/common/ui_pack/signature.cpp
    ${CDP_ROOT}/plugins/common/ui_pack/validate.cpp
    ${CDP_ROOT}/plugins/common/ui_pack/build.cpp
    ${CDP_ROOT}/plugins/common/ui_pack/resources.cpp)
target_include_directories(cdpack PRIVATE ${CDP_ROOT} ${CDP_ROOT}/core)
target_link_libraries(cdpack PRIVATE ${CMAKE_DL_LIBS} Threads::Threads
    nlohmann_json::nlohmann_json miniz::miniz unofficial-sodium::sodium
    nlohmann_json_schema_validator::validator)

install(TARGETS cdpack RUNTIME DESTINATION bin)
