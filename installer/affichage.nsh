; Type d'écran et main (cahier « Format compact et mode pile », §11) : écrits dans
; $INSTDIR\affichage.conf, que le programme lit au démarrage (lignes ecran= et main=).
; Écran : 4-3 (un seul appareil, affichage actuel), 16-9 ou 16-10 (trois appareils superposés).
; Main : droite (commandes à gauche, afficheurs à droite) ou gauche (l'inverse).
; Installation silencieuse : setup.exe /S /ECRAN=16-9 /MAIN=droite
; Sans option, une réinstallation conserve le choix précédent ; à la première installation sans
; option, 4-3 et droite en silencieux, et la page présélectionne le rapport de l'écran principal.
; Une valeur invalide donne la valeur par défaut. finition.nsh n'est pas requis.

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Var DisplayScreen
Var DisplayHand
Var DisplayScreen43
Var DisplayScreen169
Var DisplayScreen1610
Var DisplayHandRight
Var DisplayHandLeft

; Remplace la valeur de la pile par un type d'écran reconnu, ou par une chaîne vide
Function CheckDisplayScreen
  Exch $0
  ${If} $0 == "4-3"
    StrCpy $0 "4-3"
  ${ElseIf} $0 == "16-9"
    StrCpy $0 "16-9"
  ${ElseIf} $0 == "16-10"
    StrCpy $0 "16-10"
  ${Else}
    StrCpy $0 ""
  ${EndIf}
  Exch $0
FunctionEnd

; Remplace la valeur de la pile par une main reconnue, ou par une chaîne vide
Function CheckDisplayHand
  Exch $0
  ${If} $0 == "droite"
    StrCpy $0 "droite"
  ${ElseIf} $0 == "gauche"
    StrCpy $0 "gauche"
  ${Else}
    StrCpy $0 ""
  ${EndIf}
  Exch $0
FunctionEnd

; À appeler dans .onInit : options /ECRAN= et /MAIN= de la ligne de commande. Présente mais
; invalide : la valeur par défaut (4-3, droite). Absente : variable vide
Function ReadDisplayOptions
  Push $0
  Push $1
  StrCpy $DisplayScreen ""
  StrCpy $DisplayHand ""
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/ECRAN=" $1
  ${IfNot} ${Errors}
    Push $1
    Call CheckDisplayScreen
    Pop $DisplayScreen
    ${If} $DisplayScreen == ""
      StrCpy $DisplayScreen "4-3"
    ${EndIf}
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/MAIN=" $1
  ${IfNot} ${Errors}
    Push $1
    Call CheckDisplayHand
    Pop $DisplayHand
    ${If} $DisplayHand == ""
      StrCpy $DisplayHand "droite"
    ${EndIf}
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; Rapport de l'écran principal : 4-3 si inférieur à 1,45, sinon 16-10 ou 16-9 au plus proche
; (limite à 1,69, entre 1,60 et 1,78). Résultat dans $0
Function GuessDisplayScreen
  Push $1
  Push $2
  System::Call "user32::GetSystemMetrics(i 0) i .r1"
  System::Call "user32::GetSystemMetrics(i 1) i .r2"
  StrCpy $0 "4-3"
  ${If} $2 > 0
    IntOp $1 $1 * 100
    IntOp $1 $1 / $2
    ${If} $1 >= 169
      StrCpy $0 "16-9"
    ${ElseIf} $1 >= 145
      StrCpy $0 "16-10"
    ${EndIf}
  ${EndIf}
  Pop $2
  Pop $1
FunctionEnd

; Valeurs d'une installation précédente, pour celles que les options n'ont pas données
Function ReadPreviousDisplay
  Push $0
  Push $1
  Push $2
  ClearErrors
  FileOpen $0 "$INSTDIR\affichage.conf" r
  ${IfNot} ${Errors}
    ${Do}
      ClearErrors
      FileRead $0 $1
      ${If} ${Errors}
        ${Break}
      ${EndIf}
      ; Retire la fin de ligne
      StrCpy $2 $1 1 -1
      ${DoWhile} $2 == "$\n"
        StrCpy $1 $1 -1
        StrCpy $2 $1 1 -1
      ${Loop}
      ${If} $2 == "$\r"
        StrCpy $1 $1 -1
      ${EndIf}
      StrCpy $2 $1 6
      ${If} $2 == "ecran="
      ${AndIf} $DisplayScreen == ""
        StrCpy $2 $1 "" 6
        Push $2
        Call CheckDisplayScreen
        Pop $DisplayScreen
      ${EndIf}
      StrCpy $2 $1 5
      ${If} $2 == "main="
      ${AndIf} $DisplayHand == ""
        StrCpy $2 $1 "" 5
        Push $2
        Call CheckDisplayHand
        Pop $DisplayHand
      ${EndIf}
    ${Loop}
    FileClose $0
  ${EndIf}
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

; Sans choix : celui de l'installation précédente, sinon 4-3 en silencieux ou le rapport de
; l'écran, et droite
Function DefaultDisplay
  Push $0
  ${If} $DisplayScreen == ""
  ${OrIf} $DisplayHand == ""
    Call ReadPreviousDisplay
  ${EndIf}
  ${If} $DisplayScreen == ""
    ${If} ${Silent}
      StrCpy $DisplayScreen "4-3"
    ${Else}
      Call GuessDisplayScreen
      StrCpy $DisplayScreen $0
    ${EndIf}
  ${EndIf}
  ${If} $DisplayHand == ""
    StrCpy $DisplayHand "droite"
  ${EndIf}
  Pop $0
FunctionEnd

; À appeler dans une section, une fois les fichiers copiés
Function WriteDisplay
  Push $0
  Call DefaultDisplay
  FileOpen $0 "$INSTDIR\affichage.conf" w
  FileWrite $0 "# Reglages d'affichage poses par l'installation$\r$\n"
  FileWrite $0 "ecran=$DisplayScreen$\r$\n"
  FileWrite $0 "main=$DisplayHand$\r$\n"
  FileClose $0
  DetailPrint "Affichage : écran $DisplayScreen, main $DisplayHand"
  Pop $0
FunctionEnd

Function DisplayScreenPageCreate
  Call DefaultDisplay
  !insertmacro MUI_HEADER_TEXT "Type d'écran" "Choisissez l'affichage des appareils."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Sur un écran 16/9 ou 16/10, le lecteur de CD, le tuner et le lecteur USB sont affichés ensemble, superposés. Sur un écran 4/3, un seul appareil est affiché à la fois."
  Pop $0
  ${NSD_CreateRadioButton} 10u 34u 90% 12u "4/3 : un seul appareil à la fois (affichage actuel)"
  Pop $DisplayScreen43
  ${NSD_CreateRadioButton} 10u 52u 90% 12u "16/9 : trois appareils superposés"
  Pop $DisplayScreen169
  ${NSD_CreateRadioButton} 10u 70u 90% 12u "16/10 : trois appareils superposés"
  Pop $DisplayScreen1610
  ${If} $DisplayScreen == "16-9"
    ${NSD_Check} $DisplayScreen169
  ${ElseIf} $DisplayScreen == "16-10"
    ${NSD_Check} $DisplayScreen1610
  ${Else}
    ${NSD_Check} $DisplayScreen43
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function DisplayScreenPageLeave
  StrCpy $DisplayScreen "4-3"
  ${NSD_GetState} $DisplayScreen169 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $DisplayScreen "16-9"
  ${EndIf}
  ${NSD_GetState} $DisplayScreen1610 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $DisplayScreen "16-10"
  ${EndIf}
FunctionEnd

Function DisplayHandPageCreate
  Call DefaultDisplay
  ; En mode simple (4/3) la main est sans effet ; elle est tout de même enregistrée, pour qu'un
  ; changement d'écran ultérieur n'oblige pas à tout redemander
  !insertmacro MUI_HEADER_TEXT "Main dominante" "Choisissez le côté des commandes."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Les commandes se placent du côté opposé à la main dominante, les afficheurs de l'autre côté."
  Pop $0
  ${NSD_CreateRadioButton} 10u 34u 90% 12u "Droitier : commandes à gauche, afficheurs à droite"
  Pop $DisplayHandRight
  ${NSD_CreateRadioButton} 10u 52u 90% 12u "Gaucher : afficheurs à gauche, commandes à droite"
  Pop $DisplayHandLeft
  ${If} $DisplayHand == "gauche"
    ${NSD_Check} $DisplayHandLeft
  ${Else}
    ${NSD_Check} $DisplayHandRight
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function DisplayHandPageLeave
  StrCpy $DisplayHand "droite"
  ${NSD_GetState} $DisplayHandLeft $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $DisplayHand "gauche"
  ${EndIf}
FunctionEnd
