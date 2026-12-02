# Séparation des sources des appareils (règle 7 du cahier des charges du tuner,
# H1 de celui du lecteur USB ; ENF-10) : aucune bibliothèque d'un appareil ne dépend d'un
# autre, le socle commun ne dépend d'aucun, et aucune source n'inclut un fichier
# d'un autre appareil.
# Seuls les plugins d'interface (l'hôte) les réunissent.
# Usage : cmake -DSOURCE_DIR=<dépôt> -DGRAPH=<dependances.txt> -P test_dependencies.cmake

if(NOT SOURCE_DIR OR NOT EXISTS "${GRAPH}")
    message(FATAL_ERROR "SOURCE_DIR et GRAPH sont obligatoires")
endif()

set(_cd "^(cdp_cd_|cdp_ui_core$|player_engine$)")
set(_radio "^cdp_radio_")
set(_usb "^cdp_usb_")
set(_common "^(cdp_platform|cdp_audio|cdp_aac|cdp_text|cdp_ui_services|cdp_online|cdp_gles_core|cdp_web_core|cdp_host|cdp_ffmpeg)$")
set(_errors "")
set(_checked 0)

file(STRINGS "${GRAPH}" _lines)
foreach(_line IN LISTS _lines)
    string(REGEX MATCH "^([^:]+): ?(.*)$" _ "${_line}")
    set(_target "${CMAKE_MATCH_1}")
    string(REPLACE " " ";" _links "${CMAKE_MATCH_2}")
    foreach(_link IN LISTS _links)
        math(EXPR _checked "${_checked} + 1")
        if((_target MATCHES "${_radio}" AND _link MATCHES "${_cd}") OR
           (_target MATCHES "${_cd}" AND _link MATCHES "${_radio}") OR
           (_target MATCHES "${_usb}" AND (_link MATCHES "${_cd}" OR _link MATCHES "${_radio}")) OR
           ((_target MATCHES "${_cd}" OR _target MATCHES "${_radio}") AND _link MATCHES "${_usb}") OR
           (_target MATCHES "${_common}" AND (_link MATCHES "${_cd}" OR _link MATCHES "${_radio}" OR
                                              _link MATCHES "${_usb}")))
            string(APPEND _errors "\n  ${_target} dépend de ${_link}")
        endif()
    endforeach()
endforeach()
if(_checked LESS 10)
    string(APPEND _errors "\n  graphe vide ou illisible")
endif()

# Inclusions interdites : dossiers examinés, puis motif des chemins refusés
function(forbid folders pattern reason)
    foreach(_folder IN LISTS folders)
        file(GLOB_RECURSE _sources "${SOURCE_DIR}/${_folder}/*.h" "${SOURCE_DIR}/${_folder}/*.cpp")
        foreach(_source IN LISTS _sources)
            file(STRINGS "${_source}" _includes REGEX "^[ \t]*#include[ \t]+\"")
            foreach(_include IN LISTS _includes)
                if(_include MATCHES "${pattern}")
                    set(_errors "${_errors}\n  ${_source} : ${reason} : ${_include}")
                endif()
            endforeach()
        endforeach()
    endforeach()
    set(_errors "${_errors}" PARENT_SCOPE)
endfunction()

forbid("radio;plugins/radio_gles;plugins/radio_web"
    "player_champagne|player_engine|CDDrive|AudioPlayer|MusicBrainz|[/\"]ui_controller|layout_model"
    "le tuner inclut le lecteur de CD")
forbid("plugins/player_champagne_gles;plugins/player_champagne_web"
    "radio/|radio_gles|radio_web|radio_ui|radio_engine"
    "le lecteur de CD inclut le tuner")
forbid("usb"
    "radio/|radio_gles|radio_web|player_champagne|player_engine|CDDrive|AudioPlayer|MusicBrainz|[/\"]ui_controller|layout_model"
    "le lecteur USB inclut un autre appareil")
forbid("radio;plugins/radio_gles;plugins/radio_web;plugins/player_champagne_gles;plugins/player_champagne_web"
    "usb/" "un appareil inclut le lecteur USB")
forbid("plugins/common"
    "radio/|radio_gles|radio_web|player_champagne|player_engine|CDDrive|usb/"
    "le socle commun inclut un appareil")

if(_errors)
    message(FATAL_ERROR "Sources non séparées :${_errors}")
endif()
message(STATUS "Séparation des sources vérifiée (${_checked} liens)")
