# Bibliothèque native de l'application Android (cahier des charges Android, EF-AND-02).
# Inclus par le CMakeLists.txt racine quand CDP_OS_ANDROID. SDLActivity charge libmain.so et
# appelle SDL_main ; l'interface unifiée, le tuner et le lecteur USB y sont liés statiquement.

if(NOT TARGET interface_unifiee)
    message(FATAL_ERROR "Android : l'interface unifiée exige SDL3, le tuner et le lecteur USB")
endif()

add_library(main SHARED ${CMAKE_CURRENT_SOURCE_DIR}/android/native/android_main.cpp)
target_include_directories(main PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# SDL3 statique en entier : ses fonctions JNI (SDLActivity.native*) ne sont référencées que par
# la machine virtuelle, l'éditeur de liens les écarterait sinon
target_link_libraries(main PRIVATE
    interface_unifiee
    "$<LINK_LIBRARY:WHOLE_ARCHIVE,SDL3::SDL3>"
    GLESv2 EGL android log ${CMAKE_DL_LIBS})
set_target_properties(main PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/android_libs")
target_compile_options(main PRIVATE ${CDP_WARNING_FLAGS})
list(APPEND CDP_TARGETS main)
