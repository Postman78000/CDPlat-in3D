; Réglages du tuner de web radios : pays de prédilection, façade et finition,
; écrits dans $INSTDIR\webradio.conf (cahier des charges du tuner, §7).
; Le pays est demandé une seule fois ; la façade et la finition découlent de la couleur choisie
; pour les trois appareils (finition.nsh) : champagne -> façade 1, anthracite -> façade 2,
; argenté -> façade 3, acajou -> façade 1.
; Installation silencieuse : /FINITION=noir /PAYS=BE
; Une valeur absente garde le choix d'une installation précédente, sinon la valeur par défaut.
; finition.nsh doit être inclus avant ce fichier (CheckFinish).

!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "pays.nsh"

Var RadioFacade
Var RadioFinish
Var RadioCountry
; Réglages facultatifs ajoutés à la main, conservés d'une installation à l'autre
Var RadioDecoders
Var RadioFfmpegDir
Var RadioCountryList

; Remplace la valeur de la pile par une façade reconnue, ou par une chaîne vide
Function CheckRadioFacade
  Exch $0
  ${If} $0 S!= "1"
  ${AndIf} $0 S!= "2"
  ${AndIf} $0 S!= "3"
    StrCpy $0 ""
  ${EndIf}
  Exch $0
FunctionEnd

; Code de pays reconnu, en majuscules, ou chaîne vide
Function CheckRadioCountry
  Exch $0
  Push $1
  System::Call "User32::CharUpperW(w r0 r0)"
  StrCpy $1 $0
  Push $0
  Call CountryLabel
  Pop $0
  ${If} $0 != ""
    StrCpy $0 $1
  ${EndIf}
  Pop $1
  Exch $0
FunctionEnd

; Option de la ligne de commande : valeur validée par la fonction ${CHECK}, ou
; ${FALLBACK} si elle est présente mais invalide. Absente : variable vide
!macro RadioOption NAME CHECK FALLBACK VARIABLE
  ClearErrors
  ${GetOptions} $0 "${NAME}=" $1
  ${IfNot} ${Errors}
    Push $1
    Call ${CHECK}
    Pop ${VARIABLE}
    ${If} ${VARIABLE} == ""
      StrCpy ${VARIABLE} "${FALLBACK}"
    ${EndIf}
  ${EndIf}
!macroend

; À appeler dans .onInit
Function ReadRadioOptions
  Push $0
  Push $1
  StrCpy $RadioFacade ""
  StrCpy $RadioFinish ""
  StrCpy $RadioCountry ""
  ${GetParameters} $0
  !insertmacro RadioOption "/PAYS" CheckRadioCountry "FR" $RadioCountry
  Pop $1
  Pop $0
FunctionEnd

; Retire les fins de ligne de $1
!macro TrimLineEnd
  StrCpy $2 $1 1 -1
  ${DoWhile} $2 == "$\n"
    StrCpy $1 $1 -1
    StrCpy $2 $1 1 -1
  ${Loop}
  ${If} $2 == "$\r"
    StrCpy $1 $1 -1
  ${EndIf}
!macroend

; Clé ${KEY} (avec « = ») lue sur la ligne $1 : valeur validée, si la variable
; est encore vide
!macro RadioSetting KEY LENGTH CHECK VARIABLE
  StrCpy $2 $1 ${LENGTH}
  ${If} $2 == "${KEY}"
  ${AndIf} ${VARIABLE} == ""
    StrCpy $2 $1 "" ${LENGTH}
    Push $2
    Call ${CHECK}
    Pop ${VARIABLE}
  ${EndIf}
!macroend

; Choix manquants : ceux de l'installation précédente, sinon les valeurs par
; défaut ; le pays est alors celui de la région de Windows
Function DefaultRadio
  Push $0
  Push $1
  Push $2
  Push $3
  StrCpy $RadioDecoders ""
  StrCpy $RadioFfmpegDir ""
  ClearErrors
  FileOpen $0 "$INSTDIR\webradio.conf" r
  ${IfNot} ${Errors}
    ${Do}
      ClearErrors
      FileRead $0 $1
      ${If} ${Errors}
        ${ExitDo}
      ${EndIf}
      !insertmacro TrimLineEnd
      !insertmacro RadioSetting "facade=" 7 CheckRadioFacade $RadioFacade
      !insertmacro RadioSetting "finition=" 9 CheckFinish $RadioFinish
      !insertmacro RadioSetting "pays=" 5 CheckRadioCountry $RadioCountry
      StrCpy $2 $1 14
      ${If} $2 == "decodeurs_aac="
        StrCpy $RadioDecoders $1
      ${EndIf}
      StrCpy $2 $1 19
      ${If} $2 == "ffmpeg_aac_dossier="
        StrCpy $RadioFfmpegDir $1
      ${EndIf}
    ${Loop}
    FileClose $0
  ${EndIf}
  ${If} $RadioFacade == ""
    StrCpy $RadioFacade "1"
  ${EndIf}
  ${If} $RadioFinish == ""
    StrCpy $RadioFinish "champagne"
  ${EndIf}
  ${If} $RadioCountry == ""
    ; Windows 10 1709 et suivants ; absent : France
    StrCpy $3 ""
    System::Call 'kernel32::GetUserDefaultGeoName(w .r3, i 16) i .r2'
    Push $3
    Call CheckRadioCountry
    Pop $RadioCountry
    ${If} $RadioCountry == ""
      StrCpy $RadioCountry "FR"
    ${EndIf}
  ${EndIf}
  Pop $3
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

; À appeler dans une section, une fois les fichiers copiés
Function WriteRadio
  Push $0
  Call DefaultRadio
  ; Façade et finition du tuner : celles de la couleur choisie pour les trois appareils
  Call DefaultFinish
  StrCpy $RadioFinish $Finition
  ${If} $Finition == "noir"
    StrCpy $RadioFacade "2"
  ${ElseIf} $Finition == "argent"
    StrCpy $RadioFacade "3"
  ${Else}
    StrCpy $RadioFacade "1"
  ${EndIf}
  FileOpen $0 "$INSTDIR\webradio.conf" w
  FileWrite $0 "facade=$RadioFacade$\r$\n"
  FileWrite $0 "finition=$RadioFinish$\r$\n"
  FileWrite $0 "pays=$RadioCountry$\r$\n"
  ${If} $RadioDecoders != ""
    FileWrite $0 "$RadioDecoders$\r$\n"
  ${EndIf}
  ${If} $RadioFfmpegDir != ""
    FileWrite $0 "$RadioFfmpegDir$\r$\n"
  ${EndIf}
  FileClose $0
  DetailPrint "Tuner : façade $RadioFacade, finition $RadioFinish, pays $RadioCountry"
  Pop $0
FunctionEnd

Function RadioCountryPageCreate
  Call DefaultRadio
  !insertmacro MUI_HEADER_TEXT "Pays" "Les stations de ce pays sont proposées en premier, et la langue des appareils est la sienne."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Les autres pays restent accessibles à tout moment par la touche PAYS du tuner. Les textes des trois appareils s'affichent dans la langue officielle du pays (français ou anglais)."
  Pop $0
  ${NSD_CreateDropList} 10u 34u 70% 140u ""
  Pop $RadioCountryList
  !insertmacro CountryItems $RadioCountryList
  Push $RadioCountry
  Call CountryLabel
  Pop $0
  ${NSD_CB_SelectString} $RadioCountryList "$0"
  nsDialogs::Show
FunctionEnd

Function RadioCountryPageLeave
  ${NSD_GetText} $RadioCountryList $0
  ; Le code est entre les parenthèses finales
  StrCpy $0 $0 2 -3
  Push $0
  Call CheckRadioCountry
  Pop $RadioCountry
  ${If} $RadioCountry == ""
    StrCpy $RadioCountry "FR"
  ${EndIf}
FunctionEnd
