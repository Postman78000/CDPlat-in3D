#pragma once

// MetadataResolver (§6) : fonction pure. Pour des fichiers de la clé, leurs
// chemins et leurs étiquettes donnent les métadonnées résolues. Chaque champ est
// résolu séparément : étiquettes, puis nom du dossier, puis nom du fichier

#include "metadata.h"

#include <string>
#include <vector>

namespace cdpusb {

// Dossier d'un chemin relatif (« a/b/c.mp3 » → « a/b ») ; vide à la racine
std::string parentDir(const std::string& relPath);
// Nom du fichier sans son dossier
std::string fileName(const std::string& relPath);

// Dossier de l'album pour un dossier de fichiers : un dossier de disque (CD1,
// Disc 2…) est remplacé par son parent (EF-ID-03)
std::string albumDirOf(const std::string& dir);

// Numéro de disque d'un nom de dossier « CD1 », « Disc 2 », « Disque 3 » ; 0 sinon
int discNumberOfFolder(const std::string& folderName);

// Nettoyage d'un nom de dossier ou de fichier (EF-ID-05) : `_` et, sans espace,
// `.` deviennent des espaces, les mentions entre crochets de format sont
// retirées, une année entre parenthèses est extraite dans `year`
std::string normalizeName(const std::string& name, int* year = nullptr);

// Résout tous les fichiers donnés, qui peuvent venir de plusieurs dossiers.
// Rend un élément par fichier, dans le même ordre. `keyLabel` : nom de la clé,
// repli de l'album pour une piste à la racine
std::vector<ResolvedTrack> resolveTracks(const std::string& keyLabel,
                                         const std::vector<ResolverFile>& files);

// Ordre d'affichage (EF-ID-08) : albums par artiste de l'album puis année, pistes
// par disque puis numéro, sinon ordre naturel des noms de fichier
bool trackLess(const ResolvedTrack& a, const ResolvedTrack& b);
// Identité d'un album : artiste de l'album, album et dossier
std::string albumKeyOf(const ResolvedTrack& track);

} // namespace cdpusb
