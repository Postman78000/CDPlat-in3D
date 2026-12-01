# Embarque webradio.json dans un en-tête C++ (mise en page par défaut)
# Usage : cmake -DINPUT=<json> -DOUTPUT=<radio_embedded.h> -P embed_layout.cmake
if(NOT INPUT OR NOT OUTPUT)
    message(FATAL_ERROR "INPUT et OUTPUT sont obligatoires")
endif()
file(READ "${INPUT}" _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
file(WRITE "${OUTPUT}" "// Généré par embed_layout.cmake : ne pas modifier\n#pragma once\n\nnamespace radio3d::embedded {\n\ninline const unsigned char kLayoutJson[] = {${_bytes}};\n\n} // namespace radio3d::embedded\n")
