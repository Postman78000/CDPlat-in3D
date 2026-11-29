# Génère font5x7.js à partir de la table kFont5x7 de matrix_display.h
# (source unique de la police de l'afficheur à points).
# Usage : cmake -DINPUT=<matrix_display.h> -DOUTPUT=<font5x7.js> -P gen_font_js.cmake
if(NOT INPUT OR NOT OUTPUT)
    message(FATAL_ERROR "INPUT et OUTPUT sont obligatoires")
endif()

file(READ "${INPUT}" _content)
set(_hex "0x[0-9A-Fa-f][0-9A-Fa-f]")
string(REGEX MATCHALL
    "{${_hex},${_hex},${_hex},${_hex},${_hex},${_hex},${_hex}}" _glyphs "${_content}")
list(LENGTH _glyphs _count)
if(NOT _count EQUAL 95)
    message(FATAL_ERROR "95 glyphes attendus dans ${INPUT}, ${_count} trouvés")
endif()

string(REPLACE "{" "[" _glyphs "${_glyphs}")
string(REPLACE "}" "]" _glyphs "${_glyphs}")
list(JOIN _glyphs ",\n" _body)
file(WRITE "${OUTPUT}"
"// Généré par tools/gen_font_js.cmake : ne pas modifier\n\"use strict\";\nwindow.CDP_FONT5X7 = [\n${_body}\n];\n")
