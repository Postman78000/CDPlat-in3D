; Langue de l'interface 3D (EF-TXT-06). Le choix est écrit dans $INSTDIR\langue.txt, que le
; programme lit au démarrage (après --lang et CDPLAT_IN3D_LANG, avant la langue du système).
; Valeurs : auto (langue du système, par défaut), fr, en.
; Installation silencieuse : setup.exe /S /LANGUE=en
; Sans option, une réinstallation conserve le choix précédent. Le changement prend effet au
; prochain lancement.

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Var Langue
Var LangueAuto
Var LangueFr
Var LangueEn

Function CheckLanguage
  Exch $0
  ${If} $0 == "fr"
    StrCpy $0 "fr"
  ${ElseIf} $0 == "en"
    StrCpy $0 "en"
  ${ElseIf} $0 == "auto"
    StrCpy $0 "auto"
  ${Else}
    StrCpy $0 ""
  ${EndIf}
  Exch $0
FunctionEnd

; À appeler dans .onInit : option /LANGUE= de la ligne de commande
Function ReadLanguageOption
  Push $0
  Push $1
  StrCpy $Langue ""
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/LANGUE=" $1
  ${IfNot} ${Errors}
    Push $1
    Call CheckLanguage
    Pop $Langue
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; Sans choix : celui de l'installation précédente, sinon auto
Function DefaultLanguage
  Push $0
  Push $1
  ${If} $Langue == ""
    ClearErrors
    FileOpen $0 "$INSTDIR\langue.txt" r
    ${IfNot} ${Errors}
      FileRead $0 $1
      FileClose $0
      StrCpy $0 $1 1 -1
      ${DoWhile} $0 == "$\n"
        StrCpy $1 $1 -1
        StrCpy $0 $1 1 -1
      ${Loop}
      ${If} $0 == "$\r"
        StrCpy $1 $1 -1
      ${EndIf}
      Push $1
      Call CheckLanguage
      Pop $Langue
    ${EndIf}
  ${EndIf}
  ${If} $Langue == ""
    StrCpy $Langue "auto"
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; À appeler dans une section, une fois les fichiers copiés : « auto » retire le fichier
Function WriteLanguage
  Push $0
  Call DefaultLanguage
  ${If} $Langue == "auto"
    Delete "$INSTDIR\langue.txt"
  ${Else}
    FileOpen $0 "$INSTDIR\langue.txt" w
    FileWrite $0 "$Langue$\r$\n"
    FileClose $0
  ${EndIf}
  DetailPrint "Langue de l'interface : $Langue"
  Pop $0
FunctionEnd

Function LanguagePageCreate
  Call DefaultLanguage
  !insertmacro MUI_HEADER_TEXT "Langue de l'interface" "Choisissez la langue des textes affichés."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Le changement prend effet au prochain lancement. L'option --lang du programme l'emporte sur ce choix."
  Pop $0
  ${NSD_CreateRadioButton} 10u 34u 90% 12u "Langue du système (par défaut)"
  Pop $LangueAuto
  ${NSD_CreateRadioButton} 10u 52u 90% 12u "Français"
  Pop $LangueFr
  ${NSD_CreateRadioButton} 10u 70u 90% 12u "English"
  Pop $LangueEn
  ${If} $Langue == "fr"
    ${NSD_Check} $LangueFr
  ${ElseIf} $Langue == "en"
    ${NSD_Check} $LangueEn
  ${Else}
    ${NSD_Check} $LangueAuto
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function LanguagePageLeave
  StrCpy $Langue "auto"
  ${NSD_GetState} $LangueFr $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Langue "fr"
  ${EndIf}
  ${NSD_GetState} $LangueEn $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Langue "en"
  ${EndIf}
FunctionEnd
