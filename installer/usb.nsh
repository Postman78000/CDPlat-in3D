; Adresse de contact du lecteur USB (EF-COV-10, EF-INST-01).
; Elle sert de coordonnée dans l'en-tête User-Agent des requêtes envoyées à MusicBrainz et à
; Cover Art Archive pour retrouver les pochettes. Facultative : sans adresse, seules les
; pochettes locales et le cache servent.
; Le champ est posé sur la page de la finition de la façade ; la valeur est écrite dans
; $INSTDIR\usb.conf (ligne « contact= »), lu par le programme au démarrage.
; Installation silencieuse : setup.exe /S /USB_CONTACT=nom@domaine.fr
; Sans option, une réinstallation conserve la valeur précédente. La désinstallation supprime
; usb.conf.

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Var UsbContact
Var UsbContactField

; Remplace la valeur de la pile par elle-même si elle a la forme nom@domaine, sinon par une
; chaîne vide : ni espace ni tabulation ni fin de ligne, une seule arobase, un point dans le
; domaine qui n'en commence ni n'en finit la partie
Function CheckContact
  Exch $0
  Push $1
  Push $2
  Push $3
  Push $4
  Push $5
  StrLen $1 $0
  StrCpy $4 -1
  StrCpy $5 -1
  ${If} $1 == 0
  ${OrIf} $1 > 254
    Goto bad
  ${EndIf}
  StrCpy $2 0
  loop:
    ${If} $2 >= $1
      Goto check
    ${EndIf}
    StrCpy $3 $0 1 $2
    ${If} $3 == " "
    ${OrIf} $3 == "$\t"
    ${OrIf} $3 == "$\r"
    ${OrIf} $3 == "$\n"
      Goto bad
    ${EndIf}
    ${If} $3 == "@"
      ${If} $4 != -1
        Goto bad
      ${EndIf}
      StrCpy $4 $2
    ${ElseIf} $3 == "."
      ${If} $4 != -1
      ${AndIf} $5 == -1
        StrCpy $5 $2
      ${EndIf}
    ${EndIf}
    IntOp $2 $2 + 1
    Goto loop
  check:
    ; Une arobase ni première ni dernière, puis un point dans le domaine, qui ne la suit pas
    ; immédiatement et qui ne termine pas l'adresse
    ${If} $4 < 1
      Goto bad
    ${EndIf}
    IntOp $2 $1 - 1
    ${If} $4 >= $2
      Goto bad
    ${EndIf}
    ${If} $5 == -1
      Goto bad
    ${EndIf}
    IntOp $2 $4 + 1
    ${If} $5 <= $2
      Goto bad
    ${EndIf}
    StrCpy $3 $0 1 -1
    ${If} $3 == "."
      Goto bad
    ${EndIf}
    Goto end
  bad:
    StrCpy $0 ""
  end:
  Pop $5
  Pop $4
  Pop $3
  Pop $2
  Pop $1
  Exch $0
FunctionEnd

; À appeler dans .onInit : option /USB_CONTACT= de la ligne de commande
Function ReadUsbOption
  Push $0
  Push $1
  StrCpy $UsbContact ""
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/USB_CONTACT=" $1
  ${IfNot} ${Errors}
    Push $1
    Call CheckContact
    Pop $UsbContact
  ${EndIf}
  Pop $1
  Pop $0
FunctionEnd

; Sans choix : la valeur de l'installation précédente (ligne « contact= » de usb.conf)
Function DefaultUsbContact
  Push $0
  Push $1
  Push $2
  ${If} $UsbContact == ""
    ClearErrors
    FileOpen $0 "$INSTDIR\usb.conf" r
    ${IfNot} ${Errors}
      loop:
        FileRead $0 $1
        ${If} ${Errors}
          Goto done
        ${EndIf}
        StrCpy $2 $1 8
        ${If} $2 == "contact="
          StrCpy $1 $1 "" 8
          ; Retire la fin de ligne
          StrCpy $2 $1 1 -1
          trim:
          StrCpy $2 $1 1 -1
          ${If} $2 == "$\n"
          ${OrIf} $2 == "$\r"
            StrCpy $1 $1 -1
            Goto trim
          ${EndIf}
          Push $1
          Call CheckContact
          Pop $UsbContact
          Goto done
        ${EndIf}
        Goto loop
      done:
      FileClose $0
    ${EndIf}
  ${EndIf}
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

; À appeler dans une section, une fois les fichiers copiés
Function WriteUsb
  Push $0
  Call DefaultUsbContact
  FileOpen $0 "$INSTDIR\usb.conf" w
  FileWrite $0 "# Reglages poses par l'installation du lecteur USB$\r$\n"
  FileWrite $0 "# contact : adresse e-mail envoyee a MusicBrainz et Cover Art Archive (facultative)$\r$\n"
  FileWrite $0 "contact=$UsbContact$\r$\n"
  FileClose $0
  ${If} $UsbContact == ""
    DetailPrint "Adresse de contact du lecteur USB : aucune (pochettes en ligne désactivées)"
  ${Else}
    DetailPrint "Adresse de contact du lecteur USB enregistrée"
  ${EndIf}
  Pop $0
FunctionEnd

; Page dédiée, affichée à chaque installation (mise à jour comprise). L'adresse est obligatoire :
; elle est préremplie avec celle de l'installation précédente. Installation silencieuse : pas de
; page, l'option /USB_CONTACT= fait foi
Function UsbContactPageCreate
  Call DefaultUsbContact
  !insertmacro MUI_HEADER_TEXT "Adresse e-mail" "Requise pour les pochettes en ligne du lecteur USB."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 40u "Saisissez votre adresse e-mail. Elle est envoyée à MusicBrainz et à Cover Art Archive, comme ces services l'exigent, pour retrouver les pochettes des albums du lecteur USB."
  Pop $0
  ${NSD_CreateText} 0 48u 90% 12u "$UsbContact"
  Pop $UsbContactField
  nsDialogs::Show
FunctionEnd

; À la sortie de la page : adresse obligatoire et de la forme nom@domaine. Sinon la page reste affichée
Function UsbContactPageLeave
  ${NSD_GetText} $UsbContactField $0
  Push $0
  Call CheckContact
  Pop $1
  ${If} $1 == ""
    MessageBox MB_ICONEXCLAMATION "Saisissez une adresse e-mail de la forme nom@domaine.fr (sans espace)."
    Abort
  ${EndIf}
  StrCpy $UsbContact $1
FunctionEnd
