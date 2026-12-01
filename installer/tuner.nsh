; Réglages du tuner de web radios : façade, finition et pays de prédilection,
; écrits dans $INSTDIR\webradio.conf (cahier des charges du tuner, §7).
; Installation silencieuse : /RADIO_FACADE=2 /RADIO_FINITION=noir /PAYS=BE
; Une valeur absente garde le choix d'une installation précédente, sinon la
; valeur par défaut ; une valeur invalide donne la valeur par défaut.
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
Var RadioFacade1
Var RadioFacade2
Var RadioFacade3
Var RadioFinishChampagne
Var RadioFinishArgent
Var RadioFinishNoir
Var RadioCountryList
Var RadioBitmap1
Var RadioBitmap2
Var RadioBitmap3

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
  !insertmacro RadioOption "/RADIO_FACADE" CheckRadioFacade "1" $RadioFacade
  !insertmacro RadioOption "/RADIO_FINITION" CheckFinish "champagne" $RadioFinish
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

!macro Thumbnail NUMBER Y
  ${NSD_CreateBitmap} 190u ${Y}u 90u 36u ""
  Pop $0
  ${NSD_SetStretchedImage} $0 "$PLUGINSDIR\facade${NUMBER}.bmp" $RadioBitmap${NUMBER}
!macroend

Function RadioFacadePageCreate
  Call DefaultRadio
  InitPluginsDir
  File "/oname=$PLUGINSDIR\facade1.bmp" "vignettes\facade1.bmp"
  File "/oname=$PLUGINSDIR\facade2.bmp" "vignettes\facade2.bmp"
  File "/oname=$PLUGINSDIR\facade3.bmp" "vignettes\facade3.bmp"
  !insertmacro MUI_HEADER_TEXT "Façade du tuner" "Choisissez le modèle du tuner de web radios."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateRadioButton} 4u 14u 180u 12u "1 · Champagne, afficheur bleu (défaut)"
  Pop $RadioFacade1
  ${NSD_CreateRadioButton} 4u 62u 180u 12u "2 · Anthracite, afficheur ambre et VU-mètres"
  Pop $RadioFacade2
  ${NSD_CreateRadioButton} 4u 110u 180u 12u "3 · Aluminium, cadran à aiguille"
  Pop $RadioFacade3
  !insertmacro Thumbnail 1 2
  !insertmacro Thumbnail 2 50
  !insertmacro Thumbnail 3 98
  ${If} $RadioFacade == "2"
    ${NSD_Check} $RadioFacade2
  ${ElseIf} $RadioFacade == "3"
    ${NSD_Check} $RadioFacade3
  ${Else}
    ${NSD_Check} $RadioFacade1
  ${EndIf}
  nsDialogs::Show
  ${NSD_FreeImage} $RadioBitmap1
  ${NSD_FreeImage} $RadioBitmap2
  ${NSD_FreeImage} $RadioBitmap3
FunctionEnd

Function RadioFacadePageLeave
  StrCpy $RadioFacade "1"
  ${NSD_GetState} $RadioFacade2 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $RadioFacade "2"
  ${EndIf}
  ${NSD_GetState} $RadioFacade3 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $RadioFacade "3"
  ${EndIf}
FunctionEnd

Function RadioFinishPageCreate
  Call DefaultRadio
  !insertmacro MUI_HEADER_TEXT "Finition du tuner" "Choisissez le métal de la façade du tuner."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateRadioButton} 10u 20u 90% 12u "Métal brossé champagne (par défaut)"
  Pop $RadioFinishChampagne
  ${NSD_CreateRadioButton} 10u 38u 90% 12u "Métal brossé argenté"
  Pop $RadioFinishArgent
  ${NSD_CreateRadioButton} 10u 56u 90% 12u "Métal brossé noir"
  Pop $RadioFinishNoir
  ${If} $RadioFinish == "argent"
    ${NSD_Check} $RadioFinishArgent
  ${ElseIf} $RadioFinish == "noir"
    ${NSD_Check} $RadioFinishNoir
  ${Else}
    ${NSD_Check} $RadioFinishChampagne
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function RadioFinishPageLeave
  StrCpy $RadioFinish "champagne"
  ${NSD_GetState} $RadioFinishArgent $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $RadioFinish "argent"
  ${EndIf}
  ${NSD_GetState} $RadioFinishNoir $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $RadioFinish "noir"
  ${EndIf}
FunctionEnd

Function RadioCountryPageCreate
  Call DefaultRadio
  !insertmacro MUI_HEADER_TEXT "Pays de prédilection" "Les stations de ce pays sont proposées en premier."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Les autres pays restent accessibles à tout moment par la touche PAYS du tuner."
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
