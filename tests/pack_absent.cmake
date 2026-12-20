# Pack d'interface absent (EF-LOAD-04) : arrêt avec le code 3, la raison au journal et à l'écran.
# Sortie directe dans un fichier à la place de l'écran ; état isolé dans WORK.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/fb" "")
foreach(name HOME XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME XDG_RUNTIME_DIR CDPLAT_IN3D_STATE_DIR)
    set(ENV{${name}} "${WORK}")
endforeach()
set(ENV{CDPLAT_IN3D_UI_SOURCE} "")
set(ENV{CDPLAT_IN3D_UI_PACK} "${WORK}/absent.cdpack")
set(ENV{CDPLAT_IN3D_OUTPUT} framebuffer)
set(ENV{CDPLAT_IN3D_FB} "${WORK}/fb")
set(ENV{CDPLAT_IN3D_FB_GEOMETRY} 1024x600x32)

execute_process(
    COMMAND "${PLAYER}" --device "${WORK}/aucun-cd" --plugin "${PLUGIN}" --screenshot "${WORK}/erreur.png"
    RESULT_VARIABLE code ERROR_VARIABLE errors OUTPUT_QUIET TIMEOUT 60)

if(NOT code STREQUAL "3")
    message(FATAL_ERROR "code de retour attendu : 3 ; obtenu : ${code}\n${errors}")
endif()
if(NOT errors MATCHES "absent\\.cdpack" OR NOT errors MATCHES "Interface unavailable")
    message(FATAL_ERROR "raison de l'échec absente du journal :\n${errors}")
endif()
if(NOT EXISTS "${WORK}/erreur.png")
    message(FATAL_ERROR "message non dessiné à l'écran")
endif()
