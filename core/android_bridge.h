#pragma once

// Services du système Android appelés par JNI sur CdplatActivity (EF-AND-37, EF-AND-48).
// Android uniquement ; chaque appel peut venir de n'importe quel fil

#include <string>

namespace cdp::android {

// 0 hors ligne, 1 Wi-Fi, 2 autre liaison (mobile, Ethernet USB) ; 0 si le système ne répond pas
int networkType();
// Qualité du Wi-Fi de 0 à 100 ; -1 si inconnue
int wifiPercent();

// Sélecteur de dossier du système : lance le choix, interroge l'état, récupère le chemin
bool startFolderPicker();
enum class PickerState { Idle, Running, Done };
PickerState folderPickerState();
// Chemin choisi ; vide : annulé. Remet le sélecteur au repos
std::string takeFolderPickerResult();

} // namespace cdp::android
