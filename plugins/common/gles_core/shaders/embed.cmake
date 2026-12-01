# Embarque les sources des shaders et la police des popups dans un en-tête C++
# Usage : cmake -DSHADER_DIR=<dir> -DFONT=<ttf> -DOUTPUT=<embedded.h> -P embed.cmake
if(NOT SHADER_DIR OR NOT FONT OR NOT OUTPUT)
    message(FATAL_ERROR "SHADER_DIR, FONT et OUTPUT sont obligatoires")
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

file(READ "${FONT}" _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
string(APPEND _out "inline const unsigned char kPopupFont[] = {${_bytes}};\n\n} // namespace cdp3d::embedded\n")

file(WRITE "${OUTPUT}" "${_out}")
