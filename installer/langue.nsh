; Langue de l'interface 3D (EF-TXT-06). Le choix est écrit dans $INSTDIR\langue.txt, que le
; programme lit au démarrage (après --lang et CDPLAT_IN3D_LANG, avant la langue du système).
; Pas de page de choix : la langue est la langue officielle du pays demandé une seule fois
; (tuner.nsh) : français pour les pays francophones, anglais pour les autres (langues
; disponibles). L'option /LANGUE=fr|en|auto impose une langue (auto : langue du système).
; Installation silencieuse : setup.exe /S /PAYS=BE /LANGUE=en

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Var Langue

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

; Pays dont le français est la langue officielle (codes ISO sur 2 lettres, mis bout à bout)
!define FrenchCountries "FRBELUMCCHCAHTBFBJBICDCFCGCICMDJGAGNKMMGMLNERESNTDTGVUGPMQGFPFNCYTPMWFBLMF"

; Sans /LANGUE= : langue officielle du pays choisi
Function DefaultLanguage
  Push $0
  Push $1
  Push $2
  ${If} $Langue == ""
    Call DefaultRadio
    StrCpy $Langue "en"
    StrCpy $0 0
    ${Do}
      StrCpy $1 "${FrenchCountries}" 2 $0
      ${If} $1 == ""
        ${ExitDo}
      ${EndIf}
      ${If} $1 == $RadioCountry
        StrCpy $Langue "fr"
        ${ExitDo}
      ${EndIf}
      IntOp $0 $0 + 2
    ${Loop}
  ${EndIf}
  Pop $2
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
