; Installeur Windows de CDPlat-in3D (NSIS 3).
; Appelé par publish_windows.ps1, qui définit :
;   VERSION       version affichée (x.y.z)
;   OUTFILE       chemin du setup.exe produit
;   FILES_NSH     liste générée des fichiers à installer
;   UNFILES_NSH   liste générée des fichiers à désinstaller
;   PERUSER       (facultatif) installation sans droits administrateur

Unicode true
SetCompressor /SOLID lzma

!ifndef VERSION | OUTFILE | FILES_NSH | UNFILES_NSH
  !error "VERSION, OUTFILE, FILES_NSH et UNFILES_NSH sont obligatoires"
!endif

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "usb.nsh"
!include "finition.nsh"
!include "tuner.nsh"
!include "langue.nsh"
!include "affichage.nsh"

!define APPNAME "CDPlat-in3D"
!define APPEXE "cdplayer.exe"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\CDPlat-in3D"
!define WEBVIEW2_CLIENT "{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"

Name "${APPNAME} ${VERSION}"
OutFile "${OUTFILE}"
BrandingText "${APPNAME} ${VERSION}"

!ifdef PERUSER
  RequestExecutionLevel user
  InstallDir "$LOCALAPPDATA\Programs\${APPNAME}"
!else
  RequestExecutionLevel admin
  InstallDir "$PROGRAMFILES64\${APPNAME}"
!endif

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1036 "ProductName" "${APPNAME}"
VIAddVersionKey /LANG=1036 "FileDescription" "Installation de ${APPNAME}"
VIAddVersionKey /LANG=1036 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1036 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1036 "LegalCopyright" "${APPNAME}"

!define MUI_ABORTWARNING
; makensis se place dans le dossier du script : chemins relatifs au dossier installer
!define MUI_ICON "..\resources\icon\cdplat-in3d.ico"
!define MUI_UNICON "..\resources\icon\cdplat-in3d.ico"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
; Après le choix du dossier : une installation précédente propose son réglage
Page custom FinishPageCreate FinishPageLeave
; Adresse e-mail pour MusicBrainz : page à part, obligatoire, à chaque installation (EF-COV-10)
Page custom UsbContactPageCreate UsbContactPageLeave
Page custom DisplayScreenPageCreate DisplayScreenPageLeave
Page custom DisplayHandPageCreate DisplayHandPageLeave
Page custom RadioCountryPageCreate RadioCountryPageLeave
!insertmacro MUI_PAGE_INSTFILES
!ifdef PERUSER
  !define MUI_FINISHPAGE_RUN "$INSTDIR\${APPEXE}"
!endif
; En installation administrateur, pas de lancement depuis la dernière page :
; le programme hériterait des droits élevés
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "French"

!macro SelectScope
  SetRegView 64
  !ifdef PERUSER
    SetShellVarContext current
  !else
    SetShellVarContext all
  !endif
!macroend

; Le programme ne peut être remplacé ou supprimé s'il est ouvert
!macro RequireClosed
  ${If} ${FileExists} "$INSTDIR\${APPEXE}"
    ClearErrors
    FileOpen $0 "$INSTDIR\${APPEXE}" a
    ${If} ${Errors}
      MessageBox MB_ICONSTOP "${APPNAME} est en cours d'exécution. Fermez-le puis recommencez." /SD IDOK
      SetErrorLevel 2
      Abort
    ${EndIf}
    FileClose $0
  ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${APPNAME} exige Windows 64 bits." /SD IDOK
    SetErrorLevel 3
    Abort
  ${EndIf}
  !insertmacro SelectScope
  Call ReadFinishOption
  Call ReadLanguageOption
  Call ReadDisplayOptions
  Call ReadUsbOption
  Call ReadRadioOptions
FunctionEnd

Function un.onInit
  !insertmacro SelectScope
FunctionEnd

Section "${APPNAME}" SecApp
  SectionIn RO
  !insertmacro RequireClosed
  !include "${FILES_NSH}"

  SetOutPath "$INSTDIR"
  Call WriteFinish
  Call WriteLanguage
  Call WriteDisplay
  Call WriteUsb
  Call WriteRadio
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateDirectory "$SMPROGRAMS\${APPNAME}"
  CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
  CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME} (plein écran).lnk" "$INSTDIR\${APPEXE}" "--fullscreen"
  CreateShortcut "$SMPROGRAMS\${APPNAME}\Désinstaller.lnk" "$INSTDIR\uninstall.exe"

  WriteRegStr SHCTX "${UNINSTKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr SHCTX "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr SHCTX "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APPEXE}"
  WriteRegStr SHCTX "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr SHCTX "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr SHCTX "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD SHCTX "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD SHCTX "${UNINSTKEY}" "NoRepair" 1
SectionEnd

Section /o "Raccourci sur le Bureau" SecDesktop
  SetOutPath "$INSTDIR"
  CreateShortcut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
SectionEnd

; L'interface exige le runtime WebView2 (préinstallé sous Windows 11)
Section "-WebView2"
  SetRegView 64
  ReadRegStr $0 HKLM "SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\${WEBVIEW2_CLIENT}" "pv"
  ${If} $0 == ""
    ReadRegStr $0 HKCU "Software\Microsoft\EdgeUpdate\Clients\${WEBVIEW2_CLIENT}" "pv"
  ${EndIf}
  ${If} $0 == ""
  ${OrIf} $0 == "0.0.0.0"
    DetailPrint "Runtime WebView2 non détecté"
    MessageBox MB_ICONEXCLAMATION "Le runtime Microsoft WebView2 n'est pas installé. ${APPNAME} ne pourra pas afficher son interface.$\r$\n$\r$\nTéléchargement : https://developer.microsoft.com/microsoft-edge/webview2/" /SD IDOK
  ${Else}
    DetailPrint "Runtime WebView2 détecté : $0"
  ${EndIf}
  !insertmacro SelectScope
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "Lecteur de CD, tuner de web radios, interfaces et bibliothèques."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Ajoute une icône sur le Bureau."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  !insertmacro RequireClosed
  ; Seuls les fichiers installés sont supprimés ; un dossier n'est retiré que
  ; s'il est vide. Le cache et la base de données (%LOCALAPPDATA%\CDPlat-in3D,
  ; dont le sous-dossier data) et les réglages (%APPDATA%\CDPlat-in3D) sont
  ; conservés : la base n'est jamais supprimée à la désinstallation.
  !include "${UNFILES_NSH}"
  Delete "$INSTDIR\finition.txt"
  Delete "$INSTDIR\langue.txt"
  Delete "$INSTDIR\usb.conf"
  Delete "$INSTDIR\affichage.conf"
  ; Les mémoires de l'utilisateur, dans les réglages, sont conservées
  Delete "$INSTDIR\webradio.conf"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
  Delete "$SMPROGRAMS\${APPNAME}\${APPNAME} (plein écran).lnk"
  Delete "$SMPROGRAMS\${APPNAME}\Désinstaller.lnk"
  RMDir "$SMPROGRAMS\${APPNAME}"
  Delete "$DESKTOP\${APPNAME}.lnk"
  DeleteRegKey SHCTX "${UNINSTKEY}"
SectionEnd
