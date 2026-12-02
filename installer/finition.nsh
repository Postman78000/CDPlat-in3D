; Choix de la finition de la façade (interface 3D). Le choix est écrit dans
; $INSTDIR\finition.txt, que le programme lit au démarrage.
; Valeurs : champagne (par défaut), argent, noir.
; Installation silencieuse : setup.exe /S /FINITION=noir
; Sans option, une réinstallation conserve le choix précédent.

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Var Finition
Var FinitionChampagne
Var FinitionArgent
Var FinitionNoir

; Remplace la valeur de la pile par sa forme reconnue, ou par une chaîne vide.
; La comparaison de LogicLib ignore les majuscules
Function CheckFinish
  Exch $0
  ${If} $0 == "champagne"
    StrCpy $0 "champagne"
  ${ElseIf} $0 == "argent"
    StrCpy $0 "argent"
  ${ElseIf} $0 == "noir"
    StrCpy $0 "noir"
  ${Else}
    StrCpy $0 ""
  ${EndIf}
  Exch $0
FunctionEnd

; À appeler dans .onInit : option /FINITION= de la ligne de commande
Function ReadFinishOption
  Push $0
  Push $1
  StrCpy $Finition ""
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/FINITION=" $1
  ${IfNot} ${Errors}
    Push $1
    Call CheckFinish
    Pop $Finition
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; Sans choix : celui de l'installation précédente, sinon champagne
Function DefaultFinish
  Push $0
  Push $1
  ${If} $Finition == ""
    ClearErrors
    FileOpen $0 "$INSTDIR\finition.txt" r
    ${IfNot} ${Errors}
      FileRead $0 $1
      FileClose $0
      ; Retire la fin de ligne
      StrCpy $0 $1 1 -1
      ${DoWhile} $0 == "$\n"
        StrCpy $1 $1 -1
        StrCpy $0 $1 1 -1
      ${Loop}
      ${If} $0 == "$\r"
        StrCpy $1 $1 -1
      ${EndIf}
      Push $1
      Call CheckFinish
      Pop $Finition
    ${EndIf}
  ${EndIf}
  ${If} $Finition == ""
    StrCpy $Finition "champagne"
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; À appeler dans une section, une fois les fichiers copiés
Function WriteFinish
  Push $0
  Call DefaultFinish
  FileOpen $0 "$INSTDIR\finition.txt" w
  FileWrite $0 "$Finition$\r$\n"
  FileClose $0
  DetailPrint "Finition de la façade : $Finition"
  Pop $0
FunctionEnd

Function FinishPageCreate
  Call DefaultFinish
  !insertmacro MUI_HEADER_TEXT "Finition de la façade" "Choisissez l'aspect du lecteur."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "L'interface 3D affichera la façade et le tiroir CD avec ce métal. L'interface de secours en 2D n'est pas concernée."
  Pop $0
  ${NSD_CreateRadioButton} 10u 34u 90% 12u "Métal brossé champagne (par défaut)"
  Pop $FinitionChampagne
  ${NSD_CreateRadioButton} 10u 52u 90% 12u "Métal brossé argenté"
  Pop $FinitionArgent
  ${NSD_CreateRadioButton} 10u 70u 90% 12u "Métal brossé noir"
  Pop $FinitionNoir
  ${If} $Finition == "argent"
    ${NSD_Check} $FinitionArgent
  ${ElseIf} $Finition == "noir"
    ${NSD_Check} $FinitionNoir
  ${Else}
    ${NSD_Check} $FinitionChampagne
  ${EndIf}
  ; Adresse de contact du lecteur USB, à la même étape (EF-COV-10)
  Call UsbContactFieldCreate
  nsDialogs::Show
FunctionEnd

Function FinishPageLeave
  Call UsbContactFieldLeave
  StrCpy $Finition "champagne"
  ${NSD_GetState} $FinitionArgent $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Finition "argent"
  ${EndIf}
  ${NSD_GetState} $FinitionNoir $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Finition "noir"
  ${EndIf}
FunctionEnd
