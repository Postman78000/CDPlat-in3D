# Embarque les sources des shaders dans un en-tête C++
# Usage : cmake -DSHADER_DIR=<dir> -DOUTPUT=<embedded.h> -P embed.cmake
if(NOT SHADER_DIR OR NOT OUTPUT)
    message(FATAL_ERROR "SHADER_DIR et OUTPUT sont obligatoires")
endif()

set(_out "// Généré par shaders/embed.cmake : ne pas modifier\n#pragma once\n\nnamespace cdp3d::embedded {\n\n")

file(GLOB _shaders "${SHADER_DIR}/*.vert" "${SHADER_DIR}/*.frag")
list(SORT _shaders)
foreach(_file IN LISTS _shaders)
    get_filename_component(_name "${_file}" NAME)
    string(REPLACE "." "_" _symbol "${_name}")
    file(READ "${_file}" _source)
    string(APPEND _out "inline const char* const ${_symbol} = R\"GLSL(\n${_source})GLSL\";\n\n")
endforeach()

string(APPEND _out "} // namespace cdp3d::embedded\n")

file(WRITE "${OUTPUT}" "${_out}")
