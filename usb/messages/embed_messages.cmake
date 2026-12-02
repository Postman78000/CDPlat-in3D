# Embarque usb_messages_fr.json dans un en-tête C++
# Usage : cmake -DINPUT=<json> -DOUTPUT=<usb_messages_embedded.h> -P embed_messages.cmake
if(NOT INPUT OR NOT OUTPUT)
    message(FATAL_ERROR "INPUT et OUTPUT sont obligatoires")
endif()
file(READ "${INPUT}" _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
file(WRITE "${OUTPUT}" "// Généré par embed_messages.cmake : ne pas modifier\n#pragma once\n\nnamespace cdpusb::embedded {\n\ninline const unsigned char kMessagesJson[] = {${_bytes}};\n\n} // namespace cdpusb::embedded\n")
